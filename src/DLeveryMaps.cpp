#include "DLeveryMaps.h"

#include "imgui/imgui.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstring>
#include <cmath>
#include <fstream>
#include <thread>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

BAKKESMOD_PLUGIN(DLeveryMaps, "DLeveryMaps - download the maps of modifyapp.com", plugin_version, PLUGINTYPE_FREEPLAY)

namespace fs = std::filesystem;

static std::string FormatBytes(uint64_t b)
{
	char buf[64];
	if (b >= (1ull << 30)) snprintf(buf, sizeof(buf), "%.2f GB", b / double(1ull << 30));
	else if (b >= (1ull << 20)) snprintf(buf, sizeof(buf), "%.1f MB", b / double(1ull << 20));
	else snprintf(buf, sizeof(buf), "%.0f KB", b / 1024.0);
	return buf;
}

static std::string ToLower(std::string s)
{
	for (auto& c : s) c = (char)tolower((unsigned char)c);
	return s;
}

// Map list filters
static const char* kViews[] = {"All maps", "Installed", "Not installed", "Blacklisted", "Problems", "Updates"};
// Same order as dlm::Order
static const char* kOrders[] = {"Most downloaded", "Top rated", "Newest", "Name", "Biggest", "Creator"};
static const char* kReversed[] = {"Least downloaded", "Lowest rated", "Oldest", "Name (Z to A)", "Smallest", "Creator (Z to A)"};
static const char* kSortButtons[] = {"Downloads", "Rating", "Date", "Name", "Size", "Creator"};

// Same order as dlm::LocalOrder
static const char* kLocalSort[] = {"Name", "Rating", "Downloads", "Most played", "Favorites", "Creator", "Date", "Size"};
static const char* kLocalOrders[] = {"Name", "Top rated", "Most downloaded", "Most played", "Favorites first", "Creator", "Newest", "Biggest"};
static const char* kLocalReversed[] = {"Name (Z to A)", "Lowest rated", "Least downloaded", "Least played", "Favorites last", "Creator (Z to A)", "Oldest", "Smallest"};

// "Sort by" buttons: click one to sort, click it again for the other way round. True when the order changed.
static bool SortRow(const char* const* labels, const char* const* orders, const char* const* reversed, int n, int& order, bool& reverse)
{
	bool changed = false;
	ImGui::TextUnformatted("Sort by:");
	for (int i = 0; i < n; ++i) {
		const bool on = i == order;
		ImGui::SameLine();
		if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		const bool click = ImGui::Button((std::string(labels[i]) + "##sort").c_str());
		if (on) ImGui::PopStyleColor();
		if (ImGui::IsItemHovered()) ImGui::SetTooltip(on ? "Click again: %s" : "%s", (on && !reverse ? reversed : orders)[i]);
		if (click) {
			reverse = on && !reverse;
			order = i;
			changed = true;
		}
	}
	ImGui::SameLine();
	ImGui::TextColored(ImVec4(1, 0.85f, 0.3f, 1), "%s", (reverse ? reversed : orders)[order]);
	return changed;
}

// A list with columns: as tall as the window allows, with a horizontal scrollbar when the window is too narrow.
static void BeginTable(const char* id, const std::vector<std::pair<const char*, float>>& cols, bool pictures)
{
	float total = 0;
	for (auto& c : cols) total += c.second;
	const bool narrow = ImGui::GetContentRegionAvail().x < total + 30;
	if (narrow) ImGui::SetNextWindowContentSize(ImVec2(total, 0));
	ImGui::BeginChild(id, ImVec2(0, std::max(pictures ? 440.f : 340.f, ImGui::GetContentRegionAvail().y - 10)), true,
	                  narrow ? ImGuiWindowFlags_HorizontalScrollbar : 0);
	ImGui::Columns((int)cols.size(), "cols");
	const ImGuiID key = ImGui::GetID("widths");
	const int want = (pictures ? 1 : 2) + (narrow ? 2 : 0);
	if (ImGui::GetStateStorage()->GetInt(key) != want) {
		for (int i = 0; i + 1 < (int)cols.size(); ++i) ImGui::SetColumnWidth(i, cols[i].second);
		ImGui::GetStateStorage()->SetInt(key, want);
	}
	for (auto& c : cols) {
		ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1), "%s", c.first);
		ImGui::NextColumn();
	}
	ImGui::Separator();
}

static void RatingCell(double rating, int votes)
{
	if (!votes) {
		ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1), "Not rated");
		return;
	}
	ImGui::TextColored(ImVec4(1, 0.85f, 0.3f, 1), "%.1f / 5", rating);
	ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1), "%d %s", votes, votes == 1 ? "vote" : "votes");
}

static bool PlayButton()
{
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.5f, 0.25f, 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.17f, 0.64f, 0.32f, 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.1f, 0.4f, 0.2f, 1));
	const bool click = ImGui::SmallButton("  Play  ");
	ImGui::PopStyleColor(3);
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open this map in freeplay");
	return click;
}

static std::string Thousands(uint64_t n)
{
	std::string s = std::to_string(n);
	for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
	return s;
}

static bool IsInstalled(dlm::MapState s) { return s == dlm::MapState::Installed || s == dlm::MapState::Done || s == dlm::MapState::Update; }

static bool InView(int view, const dlm::MapEntry& m)
{
	switch (view) {
	case 1: return IsInstalled(m.state);
	case 2: return !IsInstalled(m.state) && m.state != dlm::MapState::Blacklisted;
	case 3: return m.state == dlm::MapState::Blacklisted;
	case 4: return m.state == dlm::MapState::Failed || m.state == dlm::MapState::NoDownload || m.state == dlm::MapState::Duplicate;
	case 5: return m.state == dlm::MapState::Update;
	default: return true;
	}
}

static void OpenUrl(const std::string& url)
{
	ShellExecuteW(nullptr, L"open", dlm::U8Path(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void DLeveryMaps::onLoad()
{
	settingsFile_ = gameWrapper->GetDataFolder() / L"DLeveryMaps" / L"settings.txt";
	LoadSettings();
	if (pathBuf_[0] == 0) {
		// First run: suggest the folder BakkesMod already uses for workshop maps.
		fs::path detected = dlm::DetectModsFolder(gameWrapper->GetBakkesModPath());
		strncpy_s(pathBuf_, dlm::PathToU8(detected).c_str(), _TRUNCATE);
	}
	mgr_.SetModsFolder(dlm::U8Path(pathBuf_));
	mgr_.SetWorkers(workers_);
	mgr_.SetUpdateInstalled(updateInstalled_);
	mgr_.SetOrder((dlm::Order)order_, reverse_);
	mgr_.SetDataFolder(settingsFile_.parent_path());
	thumbs_.SetFolder(settingsFile_.parent_path() / L"pictures");
	LoadFavorites();
	LoadPlays();

	auto gw = gameWrapper;
	mgr_.onFinished = [gw](const std::string& summary) {
		gw->Execute([summary](GameWrapper* g) { g->Toast("DLeveryMaps", summary, "default", 8.0f); });
	};

	cvarManager->registerNotifier("dlm_scan", [this](std::vector<std::string>) { mgr_.StartScan(); },
	                              "DLeveryMaps: read the latest map list", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_download_all", [this](std::vector<std::string>) { mgr_.StartDownloadNext(); },
	                              "DLeveryMaps: download and install the next maps, up to the day's limit", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_download", [this](std::vector<std::string> a) {
		if (a.size() < 2) { cvarManager->log("dlm_download <map link or number>"); return; }
		for (size_t i = 1; i < a.size(); ++i) {
			DownloadLink(a[i]);
			cvarManager->log(linkMsg_);
		}
	}, "DLeveryMaps: dlm_download <map link or number> ... downloads these maps", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_fix_duplicates", [this](std::vector<std::string>) { mgr_.StartFixDuplicates(); },
	                              "DLeveryMaps: move maps whose package name is already used out of the game", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_delete_duplicates", [this](std::vector<std::string>) { mgr_.StartDeleteDuplicates(); },
	                              "DLeveryMaps: permanently delete the duplicate maps moved out of the game", PERMISSION_ALL);
	auto ids = [](const std::vector<std::string>& args) {
		std::vector<int> v;
		for (size_t i = 1; i < args.size(); ++i)
			if (int id = atoi(args[i].c_str())) v.push_back(dlm::MapId(id)); // the number in a copied link, or the old one
		return v;
	};
	cvarManager->registerNotifier("dlm_delete", [this, ids](std::vector<std::string> a) { mgr_.StartDeleteMaps(ids(a), true); },
	                              "DLeveryMaps: dlm_delete <map id> ... deletes these maps and blacklists them", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_blacklist", [this, ids](std::vector<std::string> a) { mgr_.StartBlacklist(ids(a), true); },
	                              "DLeveryMaps: dlm_blacklist <map id> ... never download these maps", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_unblacklist", [this, ids](std::vector<std::string> a) { mgr_.StartBlacklist(ids(a), false); },
	                              "DLeveryMaps: dlm_unblacklist <map id> ... download these maps again", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_stop", [this](std::vector<std::string>) { mgr_.Cancel(); },
	                              "DLeveryMaps: stop the current job", PERMISSION_ALL);

	// Two packages with the same file name make the game show "Ambiguous package name" at startup.
	// The job also lists the player's maps.
	if (pathBuf_[0]) mgr_.StartFixDuplicates();

	ApplyBind("", false);

	cvarManager->log("DLeveryMaps loaded. Press " + (openKey_.empty() ? std::string("F2 > Plugins > DLeveryMaps") : openKey_) +
	                 " to open it. Install folder: " +
	                 std::string(pathBuf_));
}

void DLeveryMaps::onUnload()
{
	mgr_.onFinished = nullptr;
	mgr_.Stop();
	textures_.clear();
}

void DLeveryMaps::SetImGuiContext(uintptr_t ctx)
{
	ImGui::SetCurrentContext(reinterpret_cast<ImGuiContext*>(ctx));
}

static const std::string kOpenCommand = "togglemenu dleverymaps";
static bool IsOurBind(const std::string& bind) { return bind.find("dleverymaps") != std::string::npos; }

void DLeveryMaps::Render()
{
	{
		// Once, also for players who already had the smaller window: big enough for every column.
		const ImVec2 screen = ImGui::GetIO().DisplaySize;
		if (!bigWindow_ && screen.x > 0) {
			const ImVec2 size(std::min(1600.f, screen.x * 0.94f), std::min(1100.f, screen.y * 0.92f));
			ImGui::SetNextWindowSize(size, ImGuiCond_Always);
			ImGui::SetNextWindowPos(ImVec2((screen.x - size.x) / 2, (screen.y - size.y) / 2), ImGuiCond_Always);
			bigWindow_ = true;
			SaveSettings();
		}
	}
	bool open = true;
	if (ImGui::Begin("DLeveryMaps", &open)) RenderSettings();
	ImGui::End();
	if (!open) {
		auto cm = cvarManager;
		gameWrapper->Execute([cm](GameWrapper*) { cm->executeCommand(kOpenCommand); });
	}
}

bool DLeveryMaps::ShouldBlockInput()
{
	return ImGui::GetIO().WantCaptureMouse || ImGui::GetIO().WantCaptureKeyboard;
}

// Binds openKey_ to open the window. Removes our bind from oldKey. Never replaces someone else's bind unless forced.
void DLeveryMaps::ApplyBind(const std::string& oldKey, bool force)
{
	if (!oldKey.empty() && oldKey != openKey_ && IsOurBind(cvarManager->getBindStringForKey(oldKey)))
		cvarManager->removeBind(oldKey);
	bindConflict_.clear();
	if (openKey_.empty()) return;
	std::string cur = cvarManager->getBindStringForKey(openKey_);
	if (cur.empty() || IsOurBind(cur) || force) cvarManager->setBind(openKey_, kOpenCommand);
	else bindConflict_ = cur;
}

// Keys the Bind button can catch (Unreal key names, as BakkesMod binds use them).
static const char* kBindableKeys[] = {
	"F1", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
	"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V",
	"W", "X", "Y", "Z", "Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine",
	"NumPadZero", "NumPadOne", "NumPadTwo", "NumPadThree", "NumPadFour", "NumPadFive", "NumPadSix", "NumPadSeven",
	"NumPadEight", "NumPadNine", "Multiply", "Add", "Subtract", "Decimal", "Divide",
	"Insert", "Home", "End", "PageUp", "PageDown", "Delete", "Tab", "CapsLock", "Pause", "ScrollLock",
	"LeftShift", "RightShift", "LeftControl", "RightControl", "LeftAlt", "RightAlt",
	"Up", "Down", "Left", "Right", "Tilde", "Semicolon", "Equals", "Comma", "Underscore", "Period", "Slash",
	"LeftBracket", "RightBracket", "Backslash", "Quote",
	"MiddleMouseButton", "ThumbMouseButton", "ThumbMouseButton2"};
static const char* kDefaultOpenKey = "F4";

void DLeveryMaps::RenderBindSection()
{
	const ImVec4 grey(0.6f, 0.6f, 0.6f, 1), yellow(1, 0.85f, 0.3f, 1), blue(0.45f, 0.75f, 1, 1);

	if (waitingForKey_) {
		if (keyIndex_.empty())
			for (const char* k : kBindableKeys) keyIndex_.push_back({k, gameWrapper->GetFNameIndexByString(k)});
		if (gameWrapper->IsKeyPressed(gameWrapper->GetFNameIndexByString("Escape"))) {
			waitingForKey_ = false; // cancel
		} else {
			for (auto& [name, idx] : keyIndex_)
				if (idx > 0 && gameWrapper->IsKeyPressed(idx)) {
					std::string old = openKey_;
					openKey_ = name;
					waitingForKey_ = false;
					ApplyBind(old, false);
					SaveSettings();
					break;
				}
		}
	}

	ImGui::TextUnformatted("Bind: open DLeveryMaps with");
	ImGui::SameLine();
	std::string label = waitingForKey_ ? "Press a key... (Esc to cancel)"
	                    : openKey_.empty() ? "No key - click to bind" : openKey_;
	if (waitingForKey_) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.4f, 0.7f, 1));
	if (ImGui::Button((label + "###bindkey").c_str(), ImVec2(220, 0))) waitingForKey_ = !waitingForKey_;
	if (waitingForKey_) ImGui::PopStyleColor();
	if (ImGui::IsItemHovered() && !waitingForKey_) ImGui::SetTooltip("Click, then press the key you want");
	if (openKey_ != kDefaultOpenKey) {
		ImGui::SameLine();
		if (ImGui::SmallButton("Reset to F4")) {
			std::string old = openKey_;
			openKey_ = kDefaultOpenKey;
			waitingForKey_ = false;
			ApplyBind(old, false);
			SaveSettings();
		}
	}
	if (!openKey_.empty()) {
		ImGui::SameLine();
		if (ImGui::SmallButton("Unbind")) {
			std::string old = openKey_;
			openKey_.clear();
			waitingForKey_ = false;
			ApplyBind(old, false);
			SaveSettings();
		}
	}
	if (waitingForKey_)
		ImGui::TextColored(blue, "Press the key you want to use to open DLeveryMaps.");
	else if (openKey_.empty())
		ImGui::TextColored(grey, "No key: open it from F2 > Plugins > DLeveryMaps.");
	else if (bindConflict_.empty())
		ImGui::TextColored(grey, "Press %s in game to open or close this window (F2 > Plugins still works).", openKey_.c_str());
	if (!bindConflict_.empty()) {
		ImGui::TextColored(yellow, "%s is already bound to: %s", openKey_.c_str(), bindConflict_.c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton(("Use " + openKey_ + " for DLeveryMaps anyway").c_str())) ApplyBind("", true);
	}
}

void DLeveryMaps::LoadSettings()
{
	std::ifstream in(settingsFile_);
	std::string line;
	while (in && std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		size_t eq = line.find('=');
		if (eq == std::string::npos) continue;
		std::string k = line.substr(0, eq), v = line.substr(eq + 1);
		if (k == "install_path") { strncpy_s(pathBuf_, v.c_str(), _TRUNCATE); pathConfirmed_ = !v.empty(); }
		else if (k == "workers") workers_ = std::max(1, std::min(dlm::Manager::kMaxWorkers, atoi(v.c_str())));
		else if (k == "update_installed") updateInstalled_ = v == "1";
		else if (k == "show_pictures") showPictures_ = v == "1";
		else if (k == "mode") mode_ = std::max(0, std::min(3, atoi(v.c_str())));
		else if (k == "view") view_ = std::max(0, std::min((int)IM_ARRAYSIZE(kViews) - 1, atoi(v.c_str())));
		else if (k == "local_order") localOrder_ = std::max(0, std::min((int)IM_ARRAYSIZE(kLocalOrders) - 1, atoi(v.c_str())));
		else if (k == "local_reverse") localReverse_ = v == "1";
		else if (k == "big_window") bigWindow_ = v == "1";
		else if (k == "reverse") reverse_ = v == "1";
		else if (k == "order") order_ = std::max(0, std::min((int)IM_ARRAYSIZE(kOrders) - 1, atoi(v.c_str())));
		else if (k == "blacklist_on_delete") blacklistOnDelete_ = v == "1";
		else if (k == "open_key") openKey_ = v;
	}
}

void DLeveryMaps::SaveSettings()
{
	std::error_code ec;
	fs::create_directories(settingsFile_.parent_path(), ec);
	std::ofstream out(settingsFile_, std::ios::trunc);
	out << "install_path=" << pathBuf_ << "\n";
	out << "workers=" << workers_ << "\n";
	out << "update_installed=" << (updateInstalled_ ? 1 : 0) << "\n";
	out << "show_pictures=" << (showPictures_ ? 1 : 0) << "\n";
	out << "mode=" << mode_ << "\n";
	out << "view=" << view_ << "\n";
	out << "order=" << order_ << "\n";
	out << "reverse=" << (reverse_ ? 1 : 0) << "\n";
	out << "local_order=" << localOrder_ << "\n";
	out << "local_reverse=" << (localReverse_ ? 1 : 0) << "\n";
	out << "big_window=" << (bigWindow_ ? 1 : 0) << "\n";
	out << "blacklist_on_delete=" << (blacklistOnDelete_ ? 1 : 0) << "\n";
	out << "open_key=" << openKey_ << "\n";
}

void DLeveryMaps::ApplyPath()
{
	std::string p = pathBuf_;
	while (p.size() > 3 && (p.back() == '\\' || p.back() == '/' || p.back() == ' ')) p.pop_back();
	strncpy_s(pathBuf_, p.c_str(), _TRUNCATE);
	mgr_.SetModsFolder(dlm::U8Path(p));
	pathConfirmed_ = true;
	SaveSettings();
	if (!mgr_.Busy()) mgr_.StartLocalScan();
}

void DLeveryMaps::BrowseForFolder()
{
	if (browsing_.exchange(true)) return;
	std::string start = pathBuf_;
	std::thread([this, start] {
		std::string result;
		if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
			IFileOpenDialog* dlg = nullptr;
			if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
				DWORD opts = 0;
				dlg->GetOptions(&opts);
				dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
				dlg->SetTitle(L"Where should DLeveryMaps install the maps? (Rocket League mods folder)");
				IShellItem* folder = nullptr;
				std::wstring ws = dlm::U8Path(start).wstring();
				if (!ws.empty() && SUCCEEDED(SHCreateItemFromParsingName(ws.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
					dlg->SetFolder(folder);
					folder->Release();
				}
				if (SUCCEEDED(dlg->Show(nullptr))) {
					IShellItem* item = nullptr;
					if (SUCCEEDED(dlg->GetResult(&item))) {
						PWSTR p = nullptr;
						if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
							result = dlm::PathToU8(fs::path(p));
							CoTaskMemFree(p);
						}
						item->Release();
					}
				}
				dlg->Release();
			}
			CoUninitialize();
		}
		if (!result.empty()) {
			std::lock_guard<std::mutex> lk(pickMtx_);
			picked_ = result;
			hasPicked_ = true;
		}
		browsing_ = false;
	}).detach();
}

using dlm::CanDownload;

// Checks the next maps again when the list, the order or what is left for today changed. Not during a job: the
// checked maps are the ones being downloaded.
void DLeveryMaps::UpdatePicks(const dlm::Snapshot& s)
{
	if (s.busy || !s.scanned) return;
	const int left = std::max(0, s.dailyLimit - s.today);
	std::string from = std::to_string(order_) + (reverse_ ? "r" : "") + (updateInstalled_ ? "u" : "") + ":" + std::to_string(left);
	for (auto& m : s.maps)
		if (CanDownload(m.state)) from += (m.state == dlm::MapState::Update ? "+" : ",") + std::to_string(m.id);
	if (from == picksFor_) return;
	picksFor_ = from;
	picks_ = dlm::PickNext(s.maps, (dlm::Order)order_, reverse_, left, updateInstalled_, pickSkip_, pickExtra_);
}

void DLeveryMaps::SetPick(int id, bool on)
{
	(on ? picks_ : pickSkip_).insert(id);
	(on ? pickSkip_ : picks_).erase(id);
	if (on) pickExtra_.insert(id);
	else pickExtra_.erase(id);
}

// Starts one map (or puts it after the current job) and tells the player, in linkMsg_.
void DLeveryMaps::DownloadOne(const dlm::MapEntry& m, const dlm::Snapshot& s)
{
	linkOk_ = false;
	if (m.state == dlm::MapState::Installed || m.state == dlm::MapState::Done) {
		linkOk_ = true;
		linkMsg_ = "You already have " + m.title + ".";
	} else if (m.state == dlm::MapState::NoDownload) {
		linkMsg_ = m.title + " has no file to download on modifyapp.com.";
	} else if (m.state == dlm::MapState::Blacklisted) {
		linkMsg_ = m.title + " is blacklisted. Remove it from the blacklist first.";
	} else if (m.state == dlm::MapState::Duplicate) {
		linkMsg_ = m.title + " is the " + m.error + ", which you already have.";
	} else if (!CanDownload(m.state) || s.waiting.count(m.id)) {
		linkOk_ = true;
		linkMsg_ = m.title + " is already on its way.";
	} else if (s.today >= s.dailyLimit) {
		linkMsg_ = "Today's " + std::to_string(s.dailyLimit) + " maps are done. More tomorrow!";
	} else {
		if (!pathConfirmed_) ApplyPath();
		mgr_.StartDownload({m.id});
		linkOk_ = true;
		linkMsg_ = (s.busy ? "Next: " : "Downloading ") + m.title + (s.busy ? "" : "...");
	}
}

void DLeveryMaps::DownloadLink(const std::string& link)
{
	dlm::Snapshot s = mgr_.GetSnapshot();
	if (s.maps.empty()) {
		linkOk_ = false;
		linkMsg_ = "The map list is not loaded yet. Click \"Refresh list\" first.";
		return;
	}
	if (const dlm::MapEntry* m = dlm::FindMap(link, s.maps, linkMsg_)) DownloadOne(*m, s);
	else linkOk_ = false;
}

static std::string ClipboardText()
{
	std::string out;
	if (!OpenClipboard(nullptr)) return out;
	if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
		if (const wchar_t* w = (const wchar_t*)GlobalLock(h)) {
			out = dlm::PathToU8(fs::path(std::wstring(w).substr(0, 500)));
			GlobalUnlock(h);
		}
	CloseClipboard();
	return out;
}

void DLeveryMaps::RenderSettings()
{
	mgr_.StartWaiting();
	{
		std::lock_guard<std::mutex> lk(pickMtx_);
		if (hasPicked_) {
			strncpy_s(pathBuf_, picked_.c_str(), _TRUNCATE);
			hasPicked_ = false;
			ApplyPath();
		}
	}

	dlm::Snapshot s = mgr_.GetSnapshot();
	UpdatePicks(s);
	const ImVec4 green(0.4f, 0.9f, 0.4f, 1), red(1, 0.45f, 0.4f, 1), yellow(1, 0.85f, 0.3f, 1), grey(0.6f, 0.6f, 0.6f, 1);

	ImGui::TextUnformatted("Downloads the maps of modifyapp.com and installs each one in its own folder.");
	ImGui::TextColored(grey, "DLeveryMaps %s  -  DLeveryMaps.aidellm.com  -  By WeConnected from www.aidellm.com", plugin_version);
	ImGui::Separator();

	// ---- where to install
	ImGui::TextUnformatted("Install folder (Rocket League mods folder):");
	ImGui::PushItemWidth(560);
	if (ImGui::InputText("##path", pathBuf_, sizeof(pathBuf_), ImGuiInputTextFlags_EnterReturnsTrue)) ApplyPath();
	if (ImGui::IsItemDeactivatedAfterEdit()) ApplyPath();
	ImGui::PopItemWidth();
	ImGui::SameLine();
	if (ImGui::Button(browsing_ ? "Choosing..." : "Browse...")) BrowseForFolder();
	ImGui::SameLine();
	if (ImGui::Button("Auto-detect")) {
		fs::path d = dlm::DetectModsFolder(gameWrapper->GetBakkesModPath());
		if (!d.empty()) {
			strncpy_s(pathBuf_, dlm::PathToU8(d).c_str(), _TRUNCATE);
			ApplyPath();
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Open")) ShellExecuteW(nullptr, L"open", dlm::U8Path(pathBuf_).c_str(), nullptr, nullptr, SW_SHOWNORMAL);

	std::error_code ec;
	fs::path mods = dlm::U8Path(pathBuf_);
	if (pathBuf_[0] == 0)
		ImGui::TextColored(red, "Choose the folder where the maps go.");
	else if (fs::is_directory(mods, ec))
		ImGui::TextColored(green, pathConfirmed_ ? "Folder OK." : "Folder found by BakkesMod. Press Enter or Browse to confirm it.");
	else if (fs::is_directory(mods.parent_path(), ec))
		ImGui::TextColored(yellow, "This folder does not exist yet; it will be created.");
	else
		ImGui::TextColored(red, "This folder does not exist.");

	// ---- options
	ImGui::PushItemWidth(150);
	if (ImGui::SliderInt("Parallel downloads", &workers_, 1, dlm::Manager::kMaxWorkers)) { mgr_.SetWorkers(workers_); SaveSettings(); }
	ImGui::PopItemWidth();
	ImGui::SameLine(0, 30);
	if (ImGui::Checkbox("Re-download maps updated on the site", &updateInstalled_)) {
		mgr_.SetUpdateInstalled(updateInstalled_);
		SaveSettings();
	}

	RenderBindSection();

	// ---- actions
	ImGui::Spacing();
	if (!s.busy) {
		const int left = std::max(0, s.dailyLimit - s.today);
		if (left > 0) {
			const int n = s.scanned ? std::min(left, (int)picks_.size()) : left;
			if (ImGui::Button(("Download next " + std::to_string(n) + (n == 1 ? " map" : " maps") + "###next").c_str(), ImVec2(200, 30))) {
				if (!s.scanned) {
					if (!pathConfirmed_) ApplyPath();
					mgr_.StartDownloadNext();
				} else if (n > 0) {
					if (!pathConfirmed_) ApplyPath();
					mgr_.StartDownload(std::vector<int>(picks_.begin(), picks_.end()));
				} else {
					ShowBubble("No map is checked in \"Maps to download\".", false);
				}
			}
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Downloads the maps checked in \"Maps to download\".\n"
				                  "Look at them there first: uncheck the ones you don't want, check others.");
		} else {
			ImGui::TextColored(yellow, "Today's %d maps are done. More tomorrow!", s.dailyLimit);
		}
		ImGui::SameLine();
		ImGui::PushItemWidth(160);
		if (ImGui::BeginCombo("##order", (reverse_ ? kReversed : kOrders)[order_])) {
			for (int i = 0; i < IM_ARRAYSIZE(kOrders); ++i) {
				if (ImGui::Selectable(kOrders[i], i == order_ && !reverse_)) SetOrder(i, false);
				if (ImGui::Selectable(kReversed[i], i == order_ && reverse_)) SetOrder(i, true);
			}
			ImGui::EndCombo();
		}
		ImGui::PopItemWidth();
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Which maps come first");
		ImGui::SameLine();
		if (ImGui::Button("Refresh list", ImVec2(110, 30))) {
			mgr_.StartScan();
			mode_ = 3; // show what there is to download
			lastClicked_ = -1;
			SaveSettings();
		}
	} else {
		if (ImGui::Button("Stop", ImVec2(140, 30))) mgr_.Cancel();
	}
	ImGui::SameLine();
	ImGui::Button("Info", ImVec2(50, 30));
	if (ImGui::IsItemHovered()) {
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(430);
		ImGui::TextColored(yellow, "About the map list");
		ImGui::TextUnformatted("This list is not live. It is our own copy of the maps on modifyapp.com, and we update it from time to time.");
		ImGui::Spacing();
		ImGui::TextUnformatted("New maps, new versions, ratings and download counts can take a while to show up here.");
		ImGui::Spacing();
		ImGui::TextUnformatted("\"Refresh list\" gets our latest copy. For the very newest maps, look on modifyapp.com.");
		if (!s.listDate.empty()) {
			ImGui::Spacing();
			ImGui::TextColored(grey, "Your list was made on %s.", s.listDate.substr(0, 10).c_str());
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
	ImGui::SameLine();
	ImGui::TextUnformatted(s.status.c_str());

	// ---- one map, from its link
	ImGui::TextUnformatted("Download one map:");
	ImGui::SameLine();
	ImGui::PushItemWidth(430);
	bool go = ImGui::InputTextWithHint("##link", "modifyapp.com/rocket-league/maps/...", linkBuf_, sizeof(linkBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::PopItemWidth();
	ImGui::SameLine();
	if (ImGui::Button("Paste")) strncpy_s(linkBuf_, ClipboardText().c_str(), _TRUNCATE);
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Copy a map's address in your browser, then click here");
	ImGui::SameLine();
	go = ImGui::Button("Download##link") || go;
	if (go) {
		DownloadLink(linkBuf_);
		if (linkOk_) linkBuf_[0] = 0;
	}
	if (!linkMsg_.empty()) ImGui::TextColored(linkOk_ ? green : yellow, "%s", linkMsg_.c_str());

	int updates = 0, available = 0, have = 0, failed = 0, none = 0, todo = 0, dups = 0, black = 0;
	for (auto& m : s.maps) {
		if (m.state == dlm::MapState::NoDownload) { ++none; continue; }
		if (m.state == dlm::MapState::Duplicate) { ++dups; continue; }
		if (m.state == dlm::MapState::Blacklisted) { ++black; continue; }
		++available;
		if (m.state == dlm::MapState::Installed || m.state == dlm::MapState::Done) ++have;
		else if (m.state == dlm::MapState::Failed) ++failed;
		else if (m.state == dlm::MapState::Update) { ++have; ++updates; }
		else ++todo;
	}
	if (s.scanned) {
		char overlay[128];
		snprintf(overlay, sizeof(overlay), "%d / %d maps installed", have, available);
		ImGui::ProgressBar(available ? have / float(available) : 0.f, ImVec2(-1, 0), overlay);
		ImGui::Text("%d maps on the site: %d installed (%d with an update), %d to get, %d failed, %d duplicates skipped, %d blacklisted, %d without a download.",
		            (int)s.maps.size(), have, updates, todo, failed, dups, black, none);
		ImGui::Text("Today: %d of %d maps. This session: %s.", s.today, s.dailyLimit, FormatBytes(s.sessionBytes).c_str());
		ImGui::SameLine();
		ImGui::TextColored(grey, "  Map list of %s%s", s.listDate.substr(0, 10).c_str(), s.fromCache ? " (saved copy)" : "");
	} else {
		ImGui::TextColored(grey, "Press \"Refresh list\" to see the maps.");
	}

	// ---- duplicates
	ImGui::Separator();
	ImGui::TextUnformatted("Duplicate maps (\"Ambiguous package name\" popups when the game starts)");
	{
		// Size of the duplicates folder, refreshed every 3 seconds.
		static double lastCheck = -10;
		static int dupFolders = 0;
		static uint64_t dupBytes = 0;
		double now = ImGui::GetTime();
		if (now - lastCheck > 3) {
			lastCheck = now;
			dupFolders = 0;
			dupBytes = 0;
			for (auto& d : fs::directory_iterator(mgr_.DuplicatesFolder(), ec)) {
				++dupFolders;
				for (auto it = fs::recursive_directory_iterator(d.path(), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
					if (it->is_regular_file(ec)) dupBytes += it->file_size(ec);
				ec.clear();
			}
			ec.clear();
		}
		if (!s.busy) {
			if (ImGui::Button("Fix duplicates", ImVec2(140, 0))) mgr_.StartFixDuplicates();
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Keeps one copy of each map file (the game's own files always win) and moves the\n"
				                  "other folders out of the game, to:\n%s\nConsole: dlm_fix_duplicates",
				                  dlm::PathToU8(mgr_.DuplicatesFolder()).c_str());
			ImGui::SameLine();
			if (dupFolders > 0) {
				if (ImGui::Button("Delete duplicates...", ImVec2(160, 0))) ImGui::OpenPopup("Delete duplicates?");
			} else {
				ImGui::TextColored(grey, "(no moved duplicates to delete)");
			}
		}
		if (dupFolders > 0) {
			ImGui::SameLine();
			if (ImGui::Button("Open duplicates folder"))
				ShellExecuteW(nullptr, L"open", mgr_.DuplicatesFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
			ImGui::SameLine();
			ImGui::Text("%d folders moved out, %s", dupFolders, FormatBytes(dupBytes).c_str());
		}
		if (ImGui::BeginPopupModal("Delete duplicates?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("Permanently delete %d duplicate map folders (%s)?", dupFolders, FormatBytes(dupBytes).c_str());
			ImGui::TextUnformatted(dlm::PathToU8(mgr_.DuplicatesFolder()).c_str());
			ImGui::TextColored(grey, "They stay marked as duplicates, so they will not be downloaded again.");
			if (ImGui::Button("Delete", ImVec2(120, 0))) {
				mgr_.StartDeleteDuplicates();
				lastCheck = -10;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
	}

	RenderMapList(s);

	// ---- log
	ImGui::TextUnformatted("Log");
	ImGui::SameLine();
	if (ImGui::SmallButton("Clear")) mgr_.ClearLog();
	ImGui::BeginChild("log", ImVec2(0, 150), true);
	for (auto& l : s.log) {
		if (l.error) ImGui::TextColored(red, "%s", l.text.c_str());
		else ImGui::TextUnformatted(l.text.c_str());
	}
	static size_t lastCount = 0;
	if (s.log.size() != lastCount) {
		ImGui::SetScrollHereY(1.0f);
		lastCount = s.log.size();
	}
	ImGui::EndChild();
}

void* DLeveryMaps::ThumbTexture(const std::string& key, const dlm::ThumbSource& src)
{
	if (key.empty()) return nullptr;
	double now = ImGui::GetTime();
	auto it = textures_.find(key);
	if (it != textures_.end()) {
		it->second.lastUsed = now;
		return it->second.img->GetImGuiTex();
	}
	// A few new textures per frame, so scrolling stays smooth.
	if (texturesLoadedThisFrame_ >= 6) return nullptr;
	fs::path png = thumbs_.Get(key, src);
	if (png.empty()) return nullptr;
	++texturesLoadedThisFrame_;
	auto img = std::make_shared<ImageWrapper>(png, false, true);
	textures_[key] = {img, now};
	return img->GetImGuiTex();
}

// The picture of a map: from the site when we know its id, else a picture inside its folder.
static std::string LocalKey(const dlm::LocalMap& m, dlm::ThumbSource& src)
{
	if (m.id > 0) {
		src.imageUrl = m.image;
		return std::to_string(m.id);
	}
	if (m.preview.empty()) return {};
	src.localFile = m.preview;
	uint32_t h = 2166136261u; // FNV-1a of the folder name
	for (unsigned char c : m.name) h = (h ^ c) * 16777619u;
	char buf[16];
	snprintf(buf, sizeof(buf), "f_%08x", h);
	return buf;
}

void DLeveryMaps::CopyText(const std::string& text, const std::string& what)
{
	std::wstring w = dlm::U8Path(text).wstring();
	bool ok = false;
	if (OpenClipboard(nullptr)) {
		EmptyClipboard();
		if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
			memcpy(GlobalLock(h), w.c_str(), (w.size() + 1) * sizeof(wchar_t));
			GlobalUnlock(h);
			ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
			if (!ok) GlobalFree(h);
		}
		CloseClipboard();
	}
	ShowBubble(ok ? what + " copied! Paste it to a friend." : "Could not copy the link.", ok);
}

void DLeveryMaps::ShowBubble(const std::string& text, bool good)
{
	ImVec2 m = ImGui::GetMousePos();
	bubble_ = text;
	bubbleGood_ = good;
	bubbleX_ = m.x + 14;
	bubbleY_ = m.y - 34;
	bubbleUntil_ = ImGui::GetTime() + 1.8;
}

// The little "Link copied!" bubble next to where the player clicked. It fades out.
void DLeveryMaps::RenderBubble()
{
	double left = bubbleUntil_ - ImGui::GetTime();
	if (left <= 0) return;
	float alpha = left < 0.4 ? (float)(left / 0.4) : 1.f;
	ImGui::SetNextWindowPos(ImVec2(bubbleX_, bubbleY_));
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 7));
	ImGui::PushStyleColor(ImGuiCol_PopupBg, bubbleGood_ ? ImVec4(0.13f, 0.55f, 0.27f, 0.97f) : ImVec4(0.6f, 0.2f, 0.2f, 0.97f));
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 0.35f));
	ImGui::BeginTooltip();
	ImGui::TextColored(ImVec4(1, 1, 1, 1), "%s", bubble_.c_str());
	ImGui::EndTooltip();
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(3);
}

void DLeveryMaps::LoadFavorites()
{
	favorites_.clear();
	std::ifstream in(settingsFile_.parent_path() / L"favorites.txt");
	std::string line;
	while (in && std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (!line.empty() && line[0] != '#') favorites_.insert(line);
	}
}

void DLeveryMaps::SaveFavorites()
{
	std::error_code ec;
	fs::create_directories(settingsFile_.parent_path(), ec);
	std::ofstream out(settingsFile_.parent_path() / L"favorites.txt", std::ios::trunc | std::ios::binary);
	out << "# DLeveryMaps favorites: one map folder (under mods) per line\n";
	for (auto& f : favorites_) out << f << "\n";
}

void DLeveryMaps::LoadPlays()
{
	std::lock_guard<std::mutex> lk(playsMtx_);
	plays_.clear();
	std::ifstream in(settingsFile_.parent_path() / L"plays.txt");
	std::string line;
	while (in && std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		size_t tab = line.find('\t');
		if (tab == std::string::npos || line[0] == '#') continue;
		if (int n = atoi(line.c_str()); n > 0) plays_[line.substr(tab + 1)] = n;
	}
}

void DLeveryMaps::SetFavorite(const std::string& name, bool on)
{
	if (on) favorites_.insert(name);
	else favorites_.erase(name);
	SaveFavorites();
}

// A star you can click: filled yellow for a favorite, an outline otherwise.
static bool StarButton(bool on)
{
	const float size = 20;
	ImVec2 p = ImGui::GetCursorScreenPos();
	bool clicked = ImGui::InvisibleButton("star", ImVec2(size, size));
	bool hover = ImGui::IsItemHovered();
	ImVec2 c(p.x + size / 2, p.y + size / 2 + 1);
	ImVec2 pts[10];
	for (int i = 0; i < 10; ++i) {
		float r = (i % 2 == 0) ? size * 0.48f : size * 0.2f;
		float a = -1.5707963f + i * 0.6283185f;
		pts[i] = ImVec2(c.x + cosf(a) * r, c.y + sinf(a) * r);
	}
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImU32 col = on ? IM_COL32(255, 200, 40, 255) : (hover ? IM_COL32(255, 220, 120, 255) : IM_COL32(150, 150, 160, 255));
	if (on || hover)
		for (int i = 0; i < 10; ++i) dl->AddTriangleFilled(c, pts[i], pts[(i + 1) % 10], on ? col : IM_COL32(255, 220, 120, 70));
	dl->AddPolyline(pts, 10, col, true, 1.5f);
	if (hover) ImGui::SetTooltip(on ? "Remove from favorites" : "Add to favorites");
	return clicked;
}

// A link: blue, underlined on hover, hand cursor. Returns true when clicked.
static bool Link(const char* text, const char* tip = "Click to copy the link")
{
	ImGui::TextColored(ImVec4(0.45f, 0.75f, 1, 1), "%s", text);
	if (!ImGui::IsItemHovered()) return false;
	ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
	ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y), b, IM_COL32(115, 190, 255, 255));
	ImGui::SetTooltip("%s", tip);
	return ImGui::IsMouseClicked(0);
}

void DLeveryMaps::PlayMap(const dlm::LocalMap& m)
{
	std::string path = m.mapFile, title = m.title, name = m.name;
	auto cm = cvarManager;
	gameWrapper->Execute([this, cm, path, title, name](GameWrapper* gw) {
		if (gw->IsInOnlineGame()) {
			gw->Toast("DLeveryMaps", "Leave your online match first, then play the map again.", "default", 5.0f);
			return;
		}
		{
			std::lock_guard<std::mutex> lk(playsMtx_);
			++plays_[name];
			std::ofstream out(settingsFile_.parent_path() / L"plays.txt", std::ios::trunc | std::ios::binary);
			out << "# DLeveryMaps: times played, then the map folder (under mods)\n";
			for (auto& [n, count] : plays_) out << count << "\t" << n << "\n";
		}
		cm->executeCommand("closemenu settings");
		cm->executeCommand("closemenu dleverymaps");
		cm->executeCommand("load_workshop \"" + path + "\"");
	});
	ShowBubble("Starting " + title + "...", true);
}

// A picture cell: the texture, a grey box while it loads, or the hover zoom.
static void Picture(void* tex, float w, float h)
{
	if (tex) {
		ImGui::Image(tex, ImVec2(w, h));
		if (ImGui::IsItemHovered()) {
			ImGui::BeginTooltip();
			ImGui::Image(tex, ImVec2(384, 216));
			ImGui::EndTooltip();
		}
	} else {
		ImVec2 p = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(60, 60, 70, 255));
		ImGui::Dummy(ImVec2(w, h));
	}
}

void DLeveryMaps::RenderMapList(const dlm::Snapshot& s)
{
	const ImVec4 grey(0.6f, 0.6f, 0.6f, 1), blue(0.45f, 0.7f, 1, 1);

	// Pictures nobody looked at for a while give their memory back.
	texturesLoadedThisFrame_ = 0;
	double now = ImGui::GetTime();
	if (textures_.size() > 150)
		for (auto it = textures_.begin(); it != textures_.end();)
			it = now - it->second.lastUsed > 10 ? textures_.erase(it) : std::next(it);

	ImGui::Separator();
	int favCount = 0;
	for (auto& m : s.local) favCount += favorites_.count(m.name) ? 1 : 0;
	char yourLabel[64], favLabel[64];
	snprintf(yourLabel, sizeof(yourLabel), "Show your maps (%d)", (int)s.local.size());
	snprintf(favLabel, sizeof(favLabel), "Favorites (%d)", favCount);
	auto tab = [&](const char* label, int mode, float width) {
		bool on = mode_ == mode;
		if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		if (ImGui::Button(label, ImVec2(width, 26)) && !on) {
			mode_ = mode;
			lastClicked_ = -1;
			SaveSettings();
			if (mode != 1 && mode != 3 && !s.busy) mgr_.StartLocalScan();
		}
		if (on) ImGui::PopStyleColor();
	};
	tab(yourLabel, 0, 180);
	ImGui::SameLine();
	tab(favLabel, 2, 130);
	ImGui::SameLine();
	int toGet = 0;
	for (auto& m : s.maps) toGet += CanDownload(m.state) ? 1 : 0;
	tab(("Maps to download (" + std::to_string(toGet) + ")###toget").c_str(), 3, 190);
	ImGui::SameLine();
	tab("Show all maps on the site", 1, 200);
	ImGui::SameLine(0, 20);
	ImGui::PushItemWidth(180);
	ImGui::InputText("Search", filterBuf_, sizeof(filterBuf_));
	ImGui::PopItemWidth();
	ImGui::SameLine();
	if (ImGui::Checkbox("Pictures", &showPictures_)) SaveSettings();

	if (noticeUntil_ > now) ImGui::TextColored(blue, "%s", notice_.c_str());

	if (mode_ == 1 || mode_ == 3) RenderSiteList(s, mode_ == 3);
	else RenderLocalList(s, mode_ == 2);
	RenderDeletePopup(s);
	RenderBubble();
}

void DLeveryMaps::RenderLocalList(const dlm::Snapshot& s, bool favoritesOnly)
{
	const ImVec4 grey(0.6f, 0.6f, 0.6f, 1), purple(0.75f, 0.6f, 1, 1), yellow(1, 0.85f, 0.3f, 1);

	// Creator and title: from the site list, else what an older version saved.
	auto infoOf = [&](const dlm::LocalMap& m) {
		dlm::PageInfo pi{m.title, m.author};
		dlm::PageInfo page;
		if (m.id > 0 && m.author.empty() && thumbs_.Info(m.id, page)) {
			pi.author = page.author;
			if (m.title == m.name && !page.title.empty()) pi.title = page.title;
		}
		return pi;
	};

	std::string filter = ToLower(filterBuf_);
	std::vector<int> rows;
	uint64_t total = 0;
	for (int i = 0; i < (int)s.local.size(); ++i) {
		auto& m = s.local[i];
		if (favoritesOnly && !favorites_.count(m.name)) continue;
		total += m.bytes;
		if (!filter.empty()) {
			dlm::PageInfo pi = infoOf(m);
			if (ToLower(pi.title).find(filter) == std::string::npos && ToLower(pi.author).find(filter) == std::string::npos &&
			    ToLower(m.name).find(filter) == std::string::npos && ToLower(m.fileName).find(filter) == std::string::npos)
				continue;
		}
		rows.push_back(i);
	}
	std::map<std::string, const dlm::LocalMap*> byName;
	for (auto& m : s.local) byName[m.name] = &m;
	for (auto it = localSel_.begin(); it != localSel_.end();) it = byName.count(*it) ? std::next(it) : localSel_.erase(it);

	// ---- order
	std::map<int, const dlm::MapEntry*> site;
	for (auto& m : s.maps) site[m.id] = &m;
	std::map<std::string, int> plays;
	{
		std::lock_guard<std::mutex> lk(playsMtx_);
		plays = plays_;
	}
	std::map<int, dlm::LocalKey> keys; // by index in s.local
	for (int i : rows) {
		auto& m = s.local[i];
		dlm::LocalKey& k = keys[i];
		dlm::PageInfo info = infoOf(m);
		auto it = m.id > 0 ? site.find(m.id) : site.end();
		if (it != site.end()) {
			k.onSite = true;
			k.map.released = it->second->released;
			k.map.rating = it->second->rating;
			k.map.votes = it->second->votes;
			k.map.downloads = it->second->downloads;
		}
		k.map.id = m.id;
		k.map.title = info.title;
		k.map.author = info.author;
		k.map.zipBytes = m.bytes;
		k.favorite = favorites_.count(m.name) > 0;
		auto p = plays.find(m.name);
		k.plays = p == plays.end() ? 0 : p->second;
	}
	std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
		return dlm::LocalComesFirst(keys[a], keys[b], (dlm::LocalOrder)localOrder_, localReverse_);
	});

	ImGui::Text(favoritesOnly ? "%d favorite maps, %s" : "%d maps, %s", (int)(favoritesOnly ? rows.size() : s.local.size()),
	            FormatBytes(total).c_str());
	ImGui::SameLine();
	if (!s.busy && ImGui::SmallButton("Refresh")) mgr_.StartLocalScan();
	ImGui::SameLine();
	if (ImGui::SmallButton("Open mods folder")) ShellExecuteW(nullptr, L"open", dlm::U8Path(pathBuf_).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	if (!localSel_.empty()) {
		ImGui::SameLine(0, 20);
		ImGui::Text("%d selected", (int)localSel_.size());
		bool allFav = true;
		for (auto& n : localSel_) allFav &= favorites_.count(n) > 0;
		ImGui::SameLine();
		if (ImGui::Button(allFav ? "Remove from favorites" : "Add to favorites")) {
			for (auto& n : localSel_) SetFavorite(n, !allFav);
			ShowBubble(allFav ? "Removed from favorites" : "Added to favorites", true);
		}
		if (!s.busy) {
			ImGui::SameLine();
			if (ImGui::Button("Delete selected...")) {
				pendingDelete_.clear();
				for (auto& n : localSel_) {
					auto* m = byName[n];
					pendingDelete_.push_back({{m->id, m->name, m->title}, m->bytes});
				}
				openDeletePopup_ = true;
			}
			std::vector<int> ids;
			bool anyBlack = false;
			for (auto& n : localSel_)
				if (byName[n]->id > 0) {
					ids.push_back(byName[n]->id);
					anyBlack |= byName[n]->blacklisted;
				}
			if (!ids.empty()) {
				ImGui::SameLine();
				if (ImGui::Button(anyBlack ? "Remove from blacklist" : "Blacklist selected")) mgr_.StartBlacklist(ids, !anyBlack);
				if (ImGui::IsItemHovered() && !anyBlack)
					ImGui::SetTooltip("Keeps the files, but DLeveryMaps never updates or re-downloads them.");
			}
		}
	}
	if (SortRow(kLocalSort, kLocalOrders, kLocalReversed, IM_ARRAYSIZE(kLocalSort), localOrder_, localReverse_)) {
		lastClicked_ = -1;
		SaveSettings();
	}
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Most played counts the times you started a map from DLeveryMaps");
	ImGui::TextColored(grey, "Click Play (or double-click a map) to play it. Click its link to copy it. Click the star to add it to your favorites. Right-click for more.");
	ImGui::TextColored(grey, "Map file is the map's real file name (.upk/.udk): type it in Search to find a map faster. Click it to copy it.");

	if (!s.localScanned) {
		ImGui::TextColored(grey, s.busy ? "Reading your mods folder..." : "Press Refresh to list the maps in your mods folder.");
		return;
	}
	if (s.local.empty()) {
		ImGui::TextColored(grey, "No maps in this mods folder yet. Click \"Download next maps\" above.");
		return;
	}
	if (favoritesOnly && rows.empty() && filter.empty()) {
		ImGui::Spacing();
		ImGui::TextColored(yellow, "No favorites yet.");
		ImGui::TextColored(grey, "In \"Show your maps\", click the star next to a map, or right-click it > Add to favorites.");
		return;
	}

	const float thumbW = 128, thumbH = 72;
	const float lineH = ImGui::GetTextLineHeightWithSpacing();
	const float rowH = showPictures_ ? thumbH : lineH * 2;
	BeginTable(favoritesOnly ? "favs" : "yours",
	           {{"", showPictures_ ? thumbW + 16 : 8}, {"", 70}, {"Map", 280}, {"Rating", 85}, {"Downloads", 85}, {"Played", 70},
	            {"Map file (.upk)", 190}, {"Creator", 140}, {"Date", 95}, {"Size", 80}, {"Link (click to copy)", 215}}, showPictures_);

	int clickedRow = -1, playRow = -1;
	ImGuiListClipper clipper((int)rows.size(), rowH + ImGui::GetStyle().ItemSpacing.y);
	while (clipper.Step()) {
		for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
			auto& m = s.local[rows[r]];
			dlm::PageInfo info = infoOf(m);
			bool fav = favorites_.count(m.name) > 0;
			ImGui::PushID(m.name.c_str());
			bool sel = localSel_.count(m.name) > 0;

			// picture
			ImGui::Dummy(ImVec2(0, rowH));
			if (showPictures_) {
				ImGui::SameLine(0, 0);
				dlm::ThumbSource src;
				std::string key = LocalKey(m, src);
				Picture(ThumbTexture(key, src), thumbW, thumbH);
				if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) playRow = r;
			}
			ImGui::NextColumn();

			if (PlayButton()) playRow = r;
			ImGui::NextColumn();

			// star + title, then folder
			if (StarButton(fav)) {
				SetFavorite(m.name, !fav);
				ShowBubble(fav ? "Removed from favorites" : "Added to favorites", true);
			}
			ImGui::SameLine();
			if (ImGui::Selectable(info.title.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
				clickedRow = r;
				if (ImGui::IsMouseDoubleClicked(0)) playRow = r;
			}
			if (ImGui::BeginPopupContextItem("ctx")) {
				if (ImGui::MenuItem("Play in freeplay")) playRow = r;
				if (m.update && ImGui::MenuItem("Update this map")) mgr_.StartDownload({m.id});
				if (ImGui::MenuItem(fav ? "Remove from favorites" : "Add to favorites")) {
					SetFavorite(m.name, !fav);
					ShowBubble(fav ? "Removed from favorites" : "Added to favorites", true);
				}
				ImGui::Separator();
				if (m.id > 0) {
					if (ImGui::MenuItem("Share: copy the map's link")) CopyText(dlm::MapPageUrl(m.id), "Link");
					if (!m.zipUrl.empty() && ImGui::MenuItem("Copy the direct download link")) CopyText(m.zipUrl, "Download link");
					if (ImGui::MenuItem("Open on modifyapp.com")) OpenUrl(dlm::MapPageUrl(m.id));
				} else {
					ImGui::TextColored(grey, "Not from modifyapp.com: no link to share");
				}
				if (ImGui::MenuItem("Open its folder")) {
					fs::path p = dlm::U8Path(pathBuf_) / dlm::U8Path(m.name);
					if (fs::is_directory(p)) ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
					else ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + p.wstring() + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
				}
				if (!s.busy) {
					ImGui::Separator();
					if (m.id > 0) {
						if (ImGui::MenuItem("Delete & blacklist")) {
							mgr_.StartDelete({{m.id, m.name, info.title}}, true);
							localSel_.erase(m.name);
							ShowBubble("Deleted and blacklisted: " + info.title, true);
						}
						if (ImGui::IsItemHovered()) ImGui::SetTooltip("Deletes it now and never downloads it again.\nFor maps that crash or that you don't like.");
					}
					if (ImGui::MenuItem("Delete...")) {
						pendingDelete_ = {{{m.id, m.name, info.title}, m.bytes}};
						openDeletePopup_ = true;
					}
					if (m.id > 0) {
						if (m.blacklisted) {
							if (ImGui::MenuItem("Remove from blacklist")) mgr_.StartBlacklist({m.id}, false);
						} else if (ImGui::MenuItem("Blacklist (keep it, never re-download)")) {
							mgr_.StartBlacklist({m.id}, true);
						}
					}
				}
				ImGui::EndPopup();
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("Double-click to play\n%s", m.mapFile.c_str());
			if (info.title != m.name) ImGui::TextColored(grey, "%s", m.name.c_str());
			ImGui::NextColumn();

			// rating, downloads, times played
			const dlm::LocalKey& k = keys[rows[r]];
			if (k.onSite) RatingCell(k.map.rating, k.map.votes);
			else ImGui::TextColored(grey, "-");
			ImGui::NextColumn();
			ImGui::TextUnformatted(k.onSite ? Thousands(k.map.downloads).c_str() : "-");
			ImGui::NextColumn();
			if (k.plays) ImGui::Text("%d", k.plays);
			else ImGui::TextColored(grey, "-");
			ImGui::NextColumn();

			// map file: the real .upk/.udk name, easier to search for
			if (Link(m.fileName.c_str(), "Click to copy the file name")) CopyText(m.fileName, "File name");
			ImGui::NextColumn();

			// creator
			if (!info.author.empty()) ImGui::TextUnformatted(info.author.c_str());
			else if (m.id == 0) ImGui::TextColored(grey, "You (not from the site)");
			else ImGui::TextColored(grey, "...");
			ImGui::NextColumn();

			ImGui::TextUnformatted(k.map.released.empty() ? "-" : k.map.released.substr(0, 10).c_str());
			ImGui::NextColumn();
			ImGui::TextUnformatted(FormatBytes(m.bytes).c_str());
			ImGui::NextColumn();

			// link
			if (m.id > 0) {
				char link[64];
				snprintf(link, sizeof(link), "modifyapp.com/.../maps/%d", dlm::SiteId(m.id));
				if (Link(link)) CopyText(dlm::MapPageUrl(m.id), "Link");
			} else {
				ImGui::TextColored(grey, "No link");
			}
			if (m.blacklisted) ImGui::TextColored(purple, "Blacklisted");
			else if (m.update) {
				ImGui::TextColored(yellow, "Update: %s%s", m.version.empty() ? "" : (m.version + " -> ").c_str(), m.newVersion.c_str());
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Right-click the map's name > Update this map");
			}
			ImGui::NextColumn();
			ImGui::PopID();
		}
	}
	ImGui::Columns(1);
	ImGui::EndChild();

	// Click selects one map, Ctrl-click adds or removes one, Shift-click selects a range.
	if (clickedRow >= 0) {
		const std::string& name = s.local[rows[clickedRow]].name;
		auto& io = ImGui::GetIO();
		if (io.KeyShift && lastClicked_ >= 0 && lastClicked_ < (int)rows.size()) {
			int a = std::min(lastClicked_, clickedRow), b = std::max(lastClicked_, clickedRow);
			if (!io.KeyCtrl) localSel_.clear();
			for (int r = a; r <= b; ++r) localSel_.insert(s.local[rows[r]].name);
		} else if (io.KeyCtrl) {
			if (!localSel_.erase(name)) localSel_.insert(name);
			lastClicked_ = clickedRow;
		} else {
			localSel_ = {name};
			lastClicked_ = clickedRow;
		}
	}
	if (playRow >= 0) PlayMap(s.local[rows[playRow]]);
}

void DLeveryMaps::SetOrder(int order, bool reverse)
{
	order_ = order;
	reverse_ = reverse;
	lastClicked_ = -1; // the rows move: a Shift-click range starts over
	mgr_.SetOrder((dlm::Order)order_, reverse_);
	SaveSettings();
}

// picking: the maps that can be downloaded, with the next ones checked. Otherwise every map on the site.
void DLeveryMaps::RenderSiteList(const dlm::Snapshot& s, bool picking)
{
	const ImVec4 green(0.4f, 0.9f, 0.4f, 1), red(1, 0.45f, 0.4f, 1), yellow(1, 0.85f, 0.3f, 1), grey(0.6f, 0.6f, 0.6f, 1),
	    purple(0.75f, 0.6f, 1, 1);

	if (!s.scanned) {
		ImGui::TextColored(grey, s.busy ? "Reading the map list..." : "Press \"Refresh list\" above to list every map on modifyapp.com.");
		return;
	}
	if (!picking) {
		ImGui::PushItemWidth(130);
		if (ImGui::Combo("Show", &view_, kViews, IM_ARRAYSIZE(kViews))) SaveSettings();
		ImGui::PopItemWidth();
		ImGui::SameLine(0, 20);
	}
	{
		int order = order_;
		bool reverse = reverse_;
		if (SortRow(kSortButtons, kOrders, kReversed, IM_ARRAYSIZE(kSortButtons), order, reverse)) SetOrder(order, reverse);
	}

	std::string filter = ToLower(filterBuf_);
	std::vector<int> rows;
	for (int i = 0; i < (int)s.maps.size(); ++i) {
		auto& m = s.maps[i];
		// While downloading, the maps on their way stay in the list.
		if (picking ? !(CanDownload(m.state) || m.state == dlm::MapState::Queued || m.state == dlm::MapState::Downloading ||
		                m.state == dlm::MapState::Extracting || (s.busy && m.state == dlm::MapState::Done))
		            : !InView(view_, m))
			continue;
		if (!filter.empty() && ToLower(m.title).find(filter) == std::string::npos &&
		    ToLower(m.author).find(filter) == std::string::npos)
			continue;
		rows.push_back(i);
	}
	std::sort(rows.begin(), rows.end(), [&](int a, int b) {
		if (picking && updateInstalled_) { // updates come first, as in the download
			const bool ua = s.maps[a].state == dlm::MapState::Update, ub = s.maps[b].state == dlm::MapState::Update;
			if (ua != ub) return ua;
		}
		return dlm::ComesFirst(s.maps[a], s.maps[b], (dlm::Order)order_, reverse_);
	});
	std::map<int, const dlm::LocalMap*> mine;
	for (auto& m : s.local)
		if (m.id > 0) mine[m.id] = &m;

	// ---- selection and what to do with it
	std::map<int, const dlm::MapEntry*> byId;
	for (auto& m : s.maps) byId[m.id] = &m;
	for (auto it = selected_.begin(); it != selected_.end();) it = byId.count(*it) ? std::next(it) : selected_.erase(it);
	int selBlack = 0;
	for (int id : selected_)
		if (byId[id]->state == dlm::MapState::Blacklisted) ++selBlack;

	if (picking) {
		const int left = std::max(0, s.dailyLimit - s.today);
		int checked = 0;
		uint64_t bytes = 0;
		for (auto& m : s.maps)
			if (CanDownload(m.state) && picks_.count(m.id)) { ++checked; bytes += m.zipBytes; }
		ImGui::Text("%d checked, %s to download. %d left for today.", checked, FormatBytes(bytes).c_str(), left);
		ImGui::SameLine(0, 20);
		if (ImGui::SmallButton(("Check the next " + std::to_string(left) + "###checknext").c_str())) {
			pickSkip_.clear();
			pickExtra_.clear();
			picksFor_.clear(); // made again on the next frame
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Uncheck all"))
			for (auto& m : s.maps)
				if (CanDownload(m.state)) SetPick(m.id, false);
		if (checked > left && !s.busy)
			ImGui::TextColored(yellow, "Only %d more maps today: updates, then the first checked maps in this order. The others wait for tomorrow.", left);
		ImGui::TextColored(grey, "Uncheck the maps you don't want, check the ones you want, then click \"Download next\" above. Double-click a map to get just that one.");
		if (rows.empty()) {
			ImGui::TextColored(yellow, filter.empty() ? "You have every map that can be downloaded." : "No map to download matches your search.");
			return;
		}
	} else {
		ImGui::Text("%d selected", (int)selected_.size());
		ImGui::SameLine();
		if (ImGui::SmallButton("Select shown")) {
			for (int r : rows) selected_.insert(s.maps[r].id);
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Select none")) selected_.clear();
		if (!s.busy && !selected_.empty()) {
			ImGui::SameLine(0, 20);
			if (s.today < s.dailyLimit) {
				if (ImGui::Button("Download selected")) {
					if (!pathConfirmed_) ApplyPath();
					mgr_.StartDownload(std::vector<int>(selected_.begin(), selected_.end()));
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Up to %d more maps today", s.dailyLimit - s.today);
				ImGui::SameLine();
			}
			if (ImGui::Button("Delete selected...")) {
				pendingDelete_.clear();
				for (int id : selected_) pendingDelete_.push_back({{id, byId[id]->folder, byId[id]->title}, byId[id]->diskBytes});
				openDeletePopup_ = true;
			}
			if ((int)selected_.size() > selBlack) {
				ImGui::SameLine();
				if (ImGui::Button("Blacklist selected")) mgr_.StartBlacklist(std::vector<int>(selected_.begin(), selected_.end()), true);
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the files, but these maps are never downloaded again.");
			}
			if (selBlack > 0) {
				ImGui::SameLine();
				if (ImGui::Button("Remove from blacklist")) mgr_.StartBlacklist(std::vector<int>(selected_.begin(), selected_.end()), false);
			}
		}
		if (s.blacklisted > 0) {
			ImGui::SameLine(0, 20);
			ImGui::TextColored(purple, "%d blacklisted", (int)s.blacklisted);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", dlm::PathToU8(mgr_.BlacklistFile()).c_str());
		}
		ImGui::TextColored(grey, "Double-click a map to download it. Click to select it (Shift-click: a range). Right-click for more.");
	}

	// ---- the list
	const float thumbW = 128, thumbH = 72;
	const float lineH = ImGui::GetTextLineHeightWithSpacing();
	const float rowH = showPictures_ ? thumbH : lineH * 2;
	BeginTable(picking ? "toget" : "maps",
	           {{"", showPictures_ ? thumbW + 45 : 35}, {"Status", 165}, {"Map", 270}, {"Rating", 85}, {"Downloads", 85},
	            {"Map file (.upk)", 165}, {"Creator", 140}, {"Date", 95}, {"Size", 80}, {"Link (click to copy)", 215}}, showPictures_);
	const dlm::LocalMap* play = nullptr;
	int clickedRow = -1, downloadRow = -1;
	ImGuiListClipper clipper((int)rows.size(), rowH + ImGui::GetStyle().ItemSpacing.y);
	while (clipper.Step()) {
		for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
			auto& m = s.maps[rows[r]];
			ImGui::PushID(m.id);
			bool sel = (picking ? picks_ : selected_).count(m.id) > 0;

			// picture + checkbox (the dummy fixes the row height for the clipper)
			ImGui::Dummy(ImVec2(0, rowH));
			ImGui::SameLine(0, 0);
			if (ImGui::Checkbox("##sel", &sel)) clickedRow = r;
			if (showPictures_) {
				ImGui::SameLine();
				dlm::ThumbSource src;
				src.imageUrl = m.image;
				Picture(ThumbTexture(std::to_string(m.id), src), thumbW, thumbH);
				if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) downloadRow = r;
			}
			ImGui::NextColumn();

			// state
			ImVec4 c = grey;
			switch (m.state) {
			case dlm::MapState::Installed:
			case dlm::MapState::Done: c = green; break;
			case dlm::MapState::Failed:
			case dlm::MapState::NoDownload: c = red; break;
			case dlm::MapState::Update:
			case dlm::MapState::Downloading:
			case dlm::MapState::Extracting: c = yellow; break;
			case dlm::MapState::Blacklisted: c = purple; break;
			default: break;
			}
			auto own = mine.find(m.id);
			if (m.state == dlm::MapState::Downloading) {
				std::string ov = FormatBytes(m.bytesDone) + (m.bytesTotal ? " / " + FormatBytes(m.bytesTotal) : "");
				ImGui::ProgressBar(m.bytesTotal ? m.bytesDone / float(m.bytesTotal) : 0.f, ImVec2(-1, 0), ov.c_str());
			} else if (s.waiting.count(m.id)) {
				ImGui::TextColored(yellow, "Waiting");
			} else {
				ImGui::TextColored(c, "%s", dlm::StateName(m.state));
				if (CanDownload(m.state) && ImGui::SmallButton(m.state == dlm::MapState::Update ? "Update" : "Download")) {
					DownloadOne(m, s);
					ShowBubble(linkMsg_, linkOk_);
				}
				if (IsInstalled(m.state) && own != mine.end()) {
					if (m.state == dlm::MapState::Update) ImGui::SameLine();
					if (PlayButton()) play = own->second;
				}
			}
			ImGui::NextColumn();

			// title, version or error (a double-click selects and unselects: the selection stays as it was)
			if (ImGui::Selectable(m.title.c_str(), sel)) clickedRow = r;
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) downloadRow = r;
			if (ImGui::BeginPopupContextItem("ctx")) {
				if (ImGui::MenuItem("Share: copy the map's link")) CopyText(dlm::MapPageUrl(m.id), "Link");
				if (!m.url.empty() && ImGui::MenuItem("Copy the direct download link")) CopyText(m.url, "Download link");
				if (ImGui::MenuItem("Open on modifyapp.com")) OpenUrl(dlm::MapPageUrl(m.id));
				if (CanDownload(m.state) && !s.waiting.count(m.id) &&
				    ImGui::MenuItem(m.state == dlm::MapState::Update ? "Update this map" : "Download this map"))
					DownloadOne(m, s);
				if (m.diskBytes > 0 && ImGui::MenuItem("Open its folder"))
					ShellExecuteW(nullptr, L"open", (dlm::U8Path(pathBuf_) / dlm::U8Path(m.folder)).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				if (!s.busy) {
					ImGui::Separator();
					if (m.diskBytes > 0 && ImGui::MenuItem("Delete & blacklist")) {
						mgr_.StartDelete({{m.id, m.folder, m.title}}, true);
						selected_.erase(m.id);
						ShowBubble("Deleted and blacklisted: " + m.title, true);
					}
					if (m.diskBytes > 0 && ImGui::MenuItem("Delete...")) {
						pendingDelete_ = {{{m.id, m.folder, m.title}, m.diskBytes}};
						openDeletePopup_ = true;
					}
					if (m.state == dlm::MapState::Blacklisted) {
						if (ImGui::MenuItem("Remove from blacklist")) mgr_.StartBlacklist({m.id}, false);
					} else if (ImGui::MenuItem("Blacklist (never download)")) {
						mgr_.StartBlacklist({m.id}, true);
					}
				}
				ImGui::EndPopup();
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nFolder: %s", dlm::MapPageUrl(m.id).c_str(), m.folder.c_str());
			if (!m.error.empty()) {
				ImGui::TextColored(m.state == dlm::MapState::Duplicate ? grey : red, "%s", m.error.c_str());
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m.error.c_str());
			} else if (m.state == dlm::MapState::Update) {
				ImGui::TextColored(yellow, "Version %s%s", m.installedVersion.empty() ? "" : (m.installedVersion + " -> ").c_str(), m.version.c_str());
			} else if (!m.version.empty()) {
				ImGui::TextColored(grey, "Version %s", m.version.c_str());
			}
			ImGui::NextColumn();

			RatingCell(m.rating, m.votes);
			ImGui::NextColumn();
			ImGui::TextUnformatted(Thousands(m.downloads).c_str());
			ImGui::NextColumn();

			// map file: only known once the map is here
			if (own == mine.end()) {
				ImGui::TextColored(grey, "After download");
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("The site does not give the .upk name: it is inside the download.");
			} else if (Link(own->second->fileName.c_str(), "Click to copy the file name")) {
				CopyText(own->second->fileName, "File name");
			}
			ImGui::NextColumn();
			ImGui::TextUnformatted(m.author.c_str());
			ImGui::NextColumn();
			ImGui::TextUnformatted(m.released.empty() ? "-" : m.released.substr(0, 10).c_str());
			ImGui::NextColumn();
			const uint64_t size = m.diskBytes ? m.diskBytes : m.zipBytes;
			ImGui::TextUnformatted(size ? FormatBytes(size).c_str() : "-");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip(m.diskBytes ? "On your disk" : "Download size");
			ImGui::NextColumn();

			char link[64];
			snprintf(link, sizeof(link), "modifyapp.com/.../maps/%d", dlm::SiteId(m.id));
			if (Link(link)) CopyText(dlm::MapPageUrl(m.id), "Link");
			ImGui::NextColumn();
			ImGui::PopID();
		}
	}
	ImGui::Columns(1);
	ImGui::EndChild();

	if (play) PlayMap(*play);
	if (downloadRow >= 0) {
		DownloadOne(s.maps[rows[downloadRow]], s);
		ShowBubble(linkMsg_, linkOk_);
	}

	// Click toggles one map; Shift-click sets the whole range like the clicked one.
	if (clickedRow >= 0) {
		auto set = [&](int id, bool on) {
			if (picking) SetPick(id, on);
			else if (on) selected_.insert(id);
			else selected_.erase(id);
		};
		const int id = s.maps[rows[clickedRow]].id;
		const bool on = !(picking ? picks_ : selected_).count(id);
		int a = clickedRow, b = clickedRow;
		if (ImGui::GetIO().KeyShift && lastClicked_ >= 0 && lastClicked_ < (int)rows.size()) {
			a = std::min(lastClicked_, clickedRow);
			b = std::max(lastClicked_, clickedRow);
		}
		for (int r = a; r <= b; ++r) set(s.maps[rows[r]].id, on);
		lastClicked_ = clickedRow;
	}
}

void DLeveryMaps::RenderDeletePopup(const dlm::Snapshot& s)
{
	const ImVec4 grey(0.6f, 0.6f, 0.6f, 1), yellow(1, 0.85f, 0.3f, 1);
	if (openDeletePopup_) {
		ImGui::OpenPopup("Delete maps?");
		openDeletePopup_ = false;
	}
	if (!ImGui::BeginPopupModal("Delete maps?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

	uint64_t bytes = 0;
	int onDisk = 0, withId = 0;
	for (auto& [item, size] : pendingDelete_) {
		bytes += size;
		if (size) ++onDisk;
		if (item.id > 0) ++withId;
	}
	ImGui::Text("Delete %d maps from the mods folder (%s)?", onDisk, FormatBytes(bytes).c_str());
	ImGui::BeginChild("which", ImVec2(520, std::min(200.f, 20.f + 18.f * pendingDelete_.size())), true);
	for (auto& [item, size] : pendingDelete_) {
		if (size) ImGui::Text("%s  (%s)", item.title.c_str(), FormatBytes(size).c_str());
		else ImGui::TextColored(grey, "%s  (not on disk)", item.title.c_str());
	}
	ImGui::EndChild();
	if (withId > 0) {
		if (ImGui::Checkbox("Blacklist them: never download these maps again", &blacklistOnDelete_)) SaveSettings();
		if (!blacklistOnDelete_) ImGui::TextColored(yellow, "Without the blacklist, \"Download next maps\" can bring them back.");
	}
	if (withId < (int)pendingDelete_.size())
		ImGui::TextColored(grey, "Maps you added yourself are not on modifyapp.com: they are just deleted.");
	ImGui::TextColored(grey, "A map you are playing on right now cannot be deleted until you leave it.");
	ImGui::Spacing();
	if (s.busy) {
		ImGui::TextColored(yellow, "Wait for the current job to finish (or Stop it).");
	} else if (ImGui::Button("Delete", ImVec2(120, 0))) {
		std::vector<dlm::DeleteItem> items;
		for (auto& p : pendingDelete_) items.push_back(p.first);
		mgr_.StartDelete(items, blacklistOnDelete_);
		selected_.clear();
		localSel_.clear();
		pendingDelete_.clear();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel", ImVec2(120, 0))) {
		pendingDelete_.clear();
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}
