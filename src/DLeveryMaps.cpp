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

#include <cstring>
#include <fstream>
#include <thread>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

BAKKESMOD_PLUGIN(DLeveryMaps, "DLeveryMaps - download every map from bakkesplugins.com", plugin_version, PLUGINTYPE_FREEPLAY)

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

	auto gw = gameWrapper;
	mgr_.onFinished = [gw](const std::string& summary) {
		gw->Execute([summary](GameWrapper* g) { g->Toast("DLeveryMaps", summary, "default", 8.0f); });
	};

	cvarManager->registerNotifier("dlm_scan", [this](std::vector<std::string>) { mgr_.StartScan(); },
	                              "DLeveryMaps: read the map list from bakkesplugins.com", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_download_all", [this](std::vector<std::string>) { mgr_.StartDownloadAll(); },
	                              "DLeveryMaps: download and install every map", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_fix_duplicates", [this](std::vector<std::string>) { mgr_.StartFixDuplicates(); },
	                              "DLeveryMaps: move maps whose package name is already used out of the game", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_delete_duplicates", [this](std::vector<std::string>) { mgr_.StartDeleteDuplicates(); },
	                              "DLeveryMaps: permanently delete the duplicate maps moved out of the game", PERMISSION_ALL);
	cvarManager->registerNotifier("dlm_stop", [this](std::vector<std::string>) { mgr_.Cancel(); },
	                              "DLeveryMaps: stop the current job", PERMISSION_ALL);

	// Two packages with the same file name make the game show "Ambiguous package name" at startup.
	if (pathBuf_[0]) mgr_.StartFixDuplicates();

	cvarManager->log("DLeveryMaps loaded. Open F2 > Plugins > DLeveryMaps. Install folder: " +
	                 std::string(pathBuf_));
}

void DLeveryMaps::onUnload()
{
	mgr_.onFinished = nullptr;
	mgr_.Stop();
}

void DLeveryMaps::SetImGuiContext(uintptr_t ctx)
{
	ImGui::SetCurrentContext(reinterpret_cast<ImGuiContext*>(ctx));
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
		else if (k == "workers") workers_ = std::max(1, std::min(6, atoi(v.c_str())));
		else if (k == "update_installed") updateInstalled_ = v == "1";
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
}

void DLeveryMaps::ApplyPath()
{
	std::string p = pathBuf_;
	while (p.size() > 3 && (p.back() == '\\' || p.back() == '/' || p.back() == ' ')) p.pop_back();
	strncpy_s(pathBuf_, p.c_str(), _TRUNCATE);
	mgr_.SetModsFolder(dlm::U8Path(p));
	pathConfirmed_ = true;
	SaveSettings();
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

void DLeveryMaps::RenderSettings()
{
	{
		std::lock_guard<std::mutex> lk(pickMtx_);
		if (hasPicked_) {
			strncpy_s(pathBuf_, picked_.c_str(), _TRUNCATE);
			hasPicked_ = false;
			ApplyPath();
		}
	}

	dlm::Snapshot s = mgr_.GetSnapshot();
	const ImVec4 green(0.4f, 0.9f, 0.4f, 1), red(1, 0.45f, 0.4f, 1), yellow(1, 0.85f, 0.3f, 1), grey(0.6f, 0.6f, 0.6f, 1);

	ImGui::TextUnformatted("Downloads every map from bakkesplugins.com/maps and installs each one in its own folder.");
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
	if (ImGui::SliderInt("Parallel downloads", &workers_, 1, 6)) { mgr_.SetWorkers(workers_); SaveSettings(); }
	ImGui::PopItemWidth();
	ImGui::SameLine(0, 30);
	if (ImGui::Checkbox("Re-download maps updated on the site", &updateInstalled_)) {
		mgr_.SetUpdateInstalled(updateInstalled_);
		SaveSettings();
	}

	// ---- actions
	ImGui::Spacing();
	if (!s.busy) {
		if (ImGui::Button("Scan site", ImVec2(140, 30))) mgr_.StartScan();
		ImGui::SameLine();
		if (ImGui::Button("Download all maps", ImVec2(180, 30))) {
			if (!pathConfirmed_) ApplyPath();
			mgr_.StartDownloadAll();
		}

	} else {
		if (ImGui::Button("Stop", ImVec2(140, 30))) mgr_.Cancel();
	}
	ImGui::SameLine();
	ImGui::TextUnformatted(s.status.c_str());

	int available = 0, have = 0, failed = 0, none = 0, todo = 0, dups = 0;
	for (auto& m : s.maps) {
		if (m.state == dlm::MapState::NoDownload) { ++none; continue; }
		if (m.state == dlm::MapState::Duplicate) { ++dups; continue; }
		++available;
		if (m.state == dlm::MapState::Installed || m.state == dlm::MapState::Done) ++have;
		else if (m.state == dlm::MapState::Failed) ++failed;
		else ++todo;
	}
	if (s.scanned) {
		char overlay[128];
		snprintf(overlay, sizeof(overlay), "%d / %d maps installed", have, available);
		ImGui::ProgressBar(available ? have / float(available) : 0.f, ImVec2(-1, 0), overlay);
		ImGui::Text("%d maps on the site: %d installed, %d to do, %d failed, %d duplicates skipped, %d without a download.",
		            (int)s.maps.size(), have, todo, failed, dups, none);
		ImGui::Text("Downloaded this session: %s", FormatBytes(s.sessionBytes).c_str());
	} else {
		ImGui::TextColored(grey, "Press \"Scan site\" to see the maps, or \"Download all maps\" to start right away.");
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

	// ---- map list
	ImGui::Separator();
	ImGui::PushItemWidth(250);
	ImGui::InputText("Filter", filterBuf_, sizeof(filterBuf_));
	ImGui::PopItemWidth();
	ImGui::SameLine();
	ImGui::Checkbox("Hide installed", &onlyMissing_);

	std::string filter = ToLower(filterBuf_);
	std::vector<int> rows;
	for (int i = 0; i < (int)s.maps.size(); ++i) {
		auto& m = s.maps[i];
		if (onlyMissing_ && (m.state == dlm::MapState::Installed || m.state == dlm::MapState::Done ||
		                     m.state == dlm::MapState::Duplicate))
			continue;
		if (!filter.empty() && ToLower(m.title).find(filter) == std::string::npos) continue;
		rows.push_back(i);
	}

	ImGui::BeginChild("maps", ImVec2(0, 300), true);
	ImGui::Columns(3, "mapcols");
	static bool widthsSet = false;
	if (!widthsSet) {
		ImGui::SetColumnWidth(0, 380);
		ImGui::SetColumnWidth(1, 170);
		widthsSet = true;
	}
	ImGuiListClipper clipper((int)rows.size());
	while (clipper.Step()) {
		for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
			auto& m = s.maps[rows[r]];
			ImGui::TextUnformatted(m.title.c_str());
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("bakkesplugins.com/maps/%d\nFolder: %s", m.id, m.folder.c_str());
			ImGui::NextColumn();
			ImVec4 c = grey;
			switch (m.state) {
			case dlm::MapState::Installed:
			case dlm::MapState::Done: c = green; break;
			case dlm::MapState::Failed:
			case dlm::MapState::NoDownload: c = red; break;
			case dlm::MapState::Update:
			case dlm::MapState::Downloading:
			case dlm::MapState::Extracting: c = yellow; break;
			default: break;
			}
			ImGui::TextColored(c, "%s", dlm::StateName(m.state));
			ImGui::NextColumn();
			if (m.state == dlm::MapState::Downloading) {
				std::string ov = FormatBytes(m.bytesDone) + (m.bytesTotal ? " / " + FormatBytes(m.bytesTotal) : "");
				ImGui::ProgressBar(m.bytesTotal ? m.bytesDone / float(m.bytesTotal) : 0.f, ImVec2(-1, 0), ov.c_str());
			} else if (!m.error.empty()) {
				ImGui::TextColored(m.state == dlm::MapState::Duplicate ? grey : red, "%s", m.error.c_str());
			}
			ImGui::NextColumn();
		}
	}
	ImGui::Columns(1);
	ImGui::EndChild();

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
