#include "DLeveryMaps.h"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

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
#include <functional>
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

// Same order as dlm::LocalOrder
static const char* kLocalOrders[] = {"Name", "Top rated", "Most downloaded", "Most played", "Favorites first", "Creator", "Newest", "Biggest"};
static const char* kLocalReversed[] = {"Name (Z to A)", "Lowest rated", "Least downloaded", "Least played", "Favorites last", "Creator (Z to A)", "Oldest", "Smallest"};

// ---------------------------------------------------------------- look
// The colors of DLeveryMaps.aidellm.com: dark navy panels, blue for what you can click.
namespace ui {
static const ImVec4 kText(0.91f, 0.93f, 0.96f, 1), kMuted(0.6f, 0.65f, 0.76f, 1);
static const ImVec4 kAccent(0.15f, 0.39f, 0.92f, 1), kAccentHi(0.36f, 0.6f, 1, 1);
static const ImVec4 kGreen(0.4f, 0.85f, 0.5f, 1), kRed(1, 0.45f, 0.4f, 1), kYellow(1, 0.8f, 0.3f, 1), kPurple(0.75f, 0.6f, 1, 1);
static const ImVec4 kPlay(0.13f, 0.5f, 0.25f, 1), kStop(0.62f, 0.2f, 0.2f, 1);
static const ImVec4 kBg(0.043f, 0.063f, 0.125f, 0.97f), kPanel(0.071f, 0.102f, 0.188f, 1), kPanel2(0.094f, 0.133f, 0.239f, 1),
    kLine(0.141f, 0.192f, 0.329f, 1), kLineHi(0.22f, 0.3f, 0.5f, 1);

static ImU32 U32(const ImVec4& c, float alpha = -1) { return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, alpha < 0 ? c.w : alpha)); }

static const std::pair<ImGuiCol, ImVec4> kTheme[] = {
	{ImGuiCol_Text, kText}, {ImGuiCol_TextDisabled, kMuted}, {ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0)},
	{ImGuiCol_PopupBg, ImVec4(0.06f, 0.085f, 0.16f, 0.98f)}, {ImGuiCol_Border, kLine},
	{ImGuiCol_FrameBg, kPanel2}, {ImGuiCol_FrameBgHovered, kLine}, {ImGuiCol_FrameBgActive, kLineHi},
	{ImGuiCol_Button, kPanel2}, {ImGuiCol_ButtonHovered, kLine}, {ImGuiCol_ButtonActive, kLineHi},
	{ImGuiCol_Header, ImVec4(0.15f, 0.39f, 0.92f, 0.35f)}, {ImGuiCol_HeaderHovered, ImVec4(0.15f, 0.39f, 0.92f, 0.22f)},
	{ImGuiCol_HeaderActive, ImVec4(0.15f, 0.39f, 0.92f, 0.5f)},
	{ImGuiCol_Tab, kPanel}, {ImGuiCol_TabHovered, kLineHi}, {ImGuiCol_TabActive, kAccent},
	{ImGuiCol_TabUnfocused, kPanel}, {ImGuiCol_TabUnfocusedActive, kAccent},
	{ImGuiCol_CheckMark, kAccentHi}, {ImGuiCol_SliderGrab, kAccent}, {ImGuiCol_SliderGrabActive, kAccentHi},
	{ImGuiCol_Separator, kLine}, {ImGuiCol_PlotHistogram, kAccent},
	{ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0.15f)}, {ImGuiCol_ScrollbarGrab, kLine}, {ImGuiCol_ScrollbarGrabHovered, kLineHi},
	{ImGuiCol_ScrollbarGrabActive, kAccent}};

static void PushTheme()
{
	for (auto& c : kTheme) ImGui::PushStyleColor(c.first, c.second);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.f);
	ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.f);
	ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 6.f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9, 5));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 6));
}

static void PopTheme()
{
	ImGui::PopStyleVar(8);
	ImGui::PopStyleColor(IM_ARRAYSIZE(kTheme));
}
} // namespace ui

using ui::kAccent;
using ui::kMuted;
using ui::kText;

static bool ColoredButton(const char* label, const ImVec4& c, ImVec2 size = ImVec2(0, 0))
{
	ImGui::PushStyleColor(ImGuiCol_Button, c);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(std::min(1.f, c.x * 1.2f + 0.05f), std::min(1.f, c.y * 1.2f + 0.05f),
	                                                     std::min(1.f, c.z * 1.2f + 0.05f), 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(c.x * 0.8f, c.y * 0.8f, c.z * 0.8f, 1));
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
	const bool click = ImGui::Button(label, size);
	ImGui::PopStyleColor(4);
	return click;
}

static bool PrimaryButton(const char* label, ImVec2 size = ImVec2(0, 0)) { return ColoredButton(label, kAccent, size); }

// A big title. Returns the y where normal text on its line lines up with it.
static float Heading(const char* text, float scale = 1.3f)
{
	const float top = ImGui::GetCursorPosY();
	ImGuiWindow* w = ImGui::GetCurrentWindow();
	const float was = w->FontWindowScale;
	ImGui::SetWindowFontScale(was * scale);
	ImGui::TextUnformatted(text);
	ImGui::SetWindowFontScale(was);
	return top + ImGui::GetTextLineHeight() * (scale - 1) * 0.75f;
}

// "Label value" on a title's line, like "Installed 328 of 366".
static void Chip(float y, const char* label, const std::string& value, const ImVec4& color = kText)
{
	ImGui::SameLine(0, 18);
	ImGui::SetCursorPosY(y);
	ImGui::TextColored(kMuted, "%s", label);
	ImGui::SameLine(0, 5);
	ImGui::TextColored(color, "%s", value.c_str());
}

static void Tip(const char* text)
{
	ImGui::BeginTooltip();
	ImGui::PushTextWrapPos(440);
	ImGui::TextUnformatted(text);
	ImGui::PopTextWrapPos();
	ImGui::EndTooltip();
}

// A grey (?) that explains things when you point at it, so the window doesn't have to.
static void HelpMark(float y, const char* text)
{
	ImGui::SameLine(0, 14);
	ImGui::SetCursorPosY(y);
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered()) Tip(text);
}

static void MutedWrapped(const char* text)
{
	ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
	ImGui::TextWrapped("%s", text);
	ImGui::PopStyleColor();
}

// The text, cut with "..." to fit in w pixels.
static std::string Fit(const std::string& s, float w)
{
	if (ImGui::CalcTextSize(s.c_str()).x <= w) return s;
	std::string t = s;
	while (!t.empty()) {
		while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); // whole UTF-8 characters
		if (!t.empty()) t.pop_back();
		if (ImGui::CalcTextSize((t + "...").c_str()).x <= w) break;
	}
	return t + "...";
}

static void DashedRect(ImVec2 a, ImVec2 b, ImU32 col)
{
	ImDrawList* dl = ImGui::GetWindowDrawList();
	auto line = [&](ImVec2 p, ImVec2 q) {
		const float dx = q.x - p.x, dy = q.y - p.y, len = std::sqrt(dx * dx + dy * dy);
		for (float t = 0; t < len; t += 10) {
			const float e = std::min(t + 6, len);
			dl->AddLine(ImVec2(p.x + dx * t / len, p.y + dy * t / len), ImVec2(p.x + dx * e / len, p.y + dy * e / len), col, 1.2f);
		}
	};
	line(a, ImVec2(b.x, a.y));
	line(ImVec2(b.x, a.y), b);
	line(b, ImVec2(a.x, b.y));
	line(ImVec2(a.x, b.y), a);
}

// A small pill with a dot, drawn over a picture. right: p is its top-right corner. Returns its width.
static float Badge(ImVec2 p, const char* text, const ImVec4& color, bool right = false)
{
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 ts = ImGui::CalcTextSize(text);
	const float h = ts.y + 6, w = ts.x + 24;
	if (right) p.x -= w;
	dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(8, 12, 24, 225), h / 2);
	dl->AddCircleFilled(ImVec2(p.x + 10, p.y + h / 2), 3.5f, ui::U32(color));
	dl->AddText(ImVec2(p.x + 17, p.y + 3), ui::U32(color), text);
	return w;
}

// ---- cards: a grid of maps, a picture on top and a few lines under it
struct CardPlace {
	ImVec2 p;          // top-left, on the screen
	float w, imgH, h;  // width, picture height, whole height
};
struct CardProp {
	const char* label;
	std::string value;
	ImVec4 color;
};
struct CardHit {
	bool hovered = false, clicked = false, doubleClicked = false, rightClicked = false;
	float footerY = 0;
};
static const float kCardPad = 10;

static float CardBodyHeight()
{
	const float lineH = ImGui::GetTextLineHeight();
	return kCardPad + lineH + 8 + 4 * (lineH + 4) + 8 + ImGui::GetFrameHeight() + kCardPad;
}

// Lays out n cards in a grid as wide as the window, drawing only the rows you can see.
static void CardGrid(const char* id, int n, const std::function<void(int, const CardPlace&)>& draw)
{
	const float gap = 12, minW = 250;
	ImGui::BeginChild(id, ImVec2(0, std::max(300.f, ImGui::GetContentRegionAvail().y - 4)), false);
	const float avail = ImGui::GetContentRegionAvail().x;
	const int cols = std::max(1, (int)((avail + gap) / (minW + gap)));
	const float w = std::floor((avail - gap * (cols - 1)) / cols), imgH = std::floor(w * 9 / 16), h = imgH + CardBodyHeight();
	ImGuiListClipper clipper((n + cols - 1) / cols, h + gap);
	while (clipper.Step())
		for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
			const ImVec2 start = ImGui::GetCursorScreenPos();
			for (int c = 0; c < cols && row * cols + c < n; ++c) draw(row * cols + c, {ImVec2(start.x + c * (w + gap), start.y), w, imgH, h});
			ImGui::SetCursorScreenPos(start);
			ImGui::Dummy(ImVec2(avail, h + gap - ImGui::GetStyle().ItemSpacing.y));
		}
	ImGui::EndChild();
}

// Draws one card: frame, picture, title and up to 4 "label  value" lines. overlay() puts checkboxes and stars
// on the picture. The picture and the title are one big button. Leaves the cursor on the footer line.
static CardHit DrawCard(const CardPlace& c, void* tex, const std::string& title, const std::vector<CardProp>& props, bool selected,
                        const std::function<void()>& overlay)
{
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float pad = kCardPad, r = 8, lineH = ImGui::GetTextLineHeight();
	const ImVec2 a = c.p, b(c.p.x + c.w, c.p.y + c.h), imgB(b.x, a.y + c.imgH);
	const bool hoverCard = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(a, b);

	dl->AddRectFilled(a, b, ui::U32(hoverCard ? ui::kPanel2 : ui::kPanel), r);
	if (tex) dl->AddImageRounded(tex, a, imgB, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, r, ImDrawCornerFlags_Top);
	else dl->AddRectFilled(a, imgB, ui::U32(ui::kLine, 0.6f), r, ImDrawCornerFlags_Top);

	// What sits on the picture comes first: it wins the mouse over the big button.
	if (overlay) overlay();

	CardHit hit;
	ImGui::SetCursorScreenPos(a);
	ImGui::InvisibleButton("card", ImVec2(c.w, c.imgH + pad + lineH + 4));
	hit.hovered = ImGui::IsItemHovered();
	hit.clicked = ImGui::IsItemClicked(0);
	hit.doubleClicked = hit.hovered && ImGui::IsMouseDoubleClicked(0);
	hit.rightClicked = hoverCard && ImGui::IsMouseClicked(1);

	float y = a.y + c.imgH + pad;
	dl->AddText(ImVec2(a.x + pad, y), ui::U32(kText), Fit(title, c.w - 2 * pad).c_str());
	y += lineH + 8;
	for (auto& p : props) {
		dl->AddText(ImVec2(a.x + pad, y), ui::U32(kMuted), p.label);
		const std::string v = Fit(p.value, c.w * 0.62f);
		dl->AddText(ImVec2(b.x - pad - ImGui::CalcTextSize(v.c_str()).x, y), ui::U32(p.color), v.c_str());
		y += lineH + 4;
	}
	hit.footerY = b.y - pad - ImGui::GetFrameHeight();
	dl->AddLine(ImVec2(a.x + pad, hit.footerY - 7), ImVec2(b.x - pad, hit.footerY - 7), ui::U32(ui::kLine));
	if (selected) dl->AddRect(a, b, ui::U32(ui::kAccentHi), r, ImDrawCornerFlags_All, 2.f);
	else dl->AddRect(a, b, ui::U32(hoverCard ? ui::kLineHi : ui::kLine), r);
	ImGui::SetCursorScreenPos(ImVec2(a.x + pad, hit.footerY));
	return hit;
}

// "More >" at the right end of a card's footer.
static bool MoreButton(const CardPlace& c, float footerY)
{
	const char* label = "More  >";
	const float w = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2;
	ImGui::SetCursorScreenPos(ImVec2(c.p.x + c.w - kCardPad - w, footerY));
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
	const bool click = ImGui::Button(label);
	ImGui::PopStyleColor(2);
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Share, open on the site, delete, blacklist...");
	return click;
}

static std::string RatingText(double rating, int votes)
{
	if (!votes) return "Not rated";
	char buf[48];
	snprintf(buf, sizeof(buf), "%.1f / 5  (%d)", rating, votes);
	return buf;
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
	ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::kBg);
	ImGui::PushStyleColor(ImGuiCol_TitleBg, ui::kPanel);
	ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ui::kPanel);
	ImGui::PushStyleColor(ImGuiCol_Border, ui::kLine);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
	const bool shown = ImGui::Begin("DLeveryMaps", &open);
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(4);
	if (shown) RenderSettings();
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

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Open DLeveryMaps with");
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
		else if (k == "top_tab") topTab_ = std::max(0, std::min(5, atoi(v.c_str())));
		else if (k == "layout") layout_ = v == "1" ? 1 : 0;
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
	out << "layout=" << layout_ << "\n";
	out << "top_tab=" << topTab_ << "\n";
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

// ---------------------------------------------------------------- the window
// Header with the main buttons, then tabs: My maps, Favorites, Get new maps, All maps, Settings, Log.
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
	ui::PushTheme();
	RenderHeader(s);
	RenderTabs(s);
	RenderDeletePopup(s);
	RenderBubble();
	ui::PopTheme();
}

// Starts "Download next": the maps checked in "Get new maps", or the next ones when the list isn't read yet.
void DLeveryMaps::DownloadNext(const dlm::Snapshot& s)
{
	const int left = std::max(0, s.dailyLimit - s.today);
	const int n = s.scanned ? std::min(left, (int)picks_.size()) : left;
	if (!pathConfirmed_) ApplyPath();
	if (!s.scanned) mgr_.StartDownloadNext();
	else if (n > 0) mgr_.StartDownload(std::vector<int>(picks_.begin(), picks_.end()));
	else ShowBubble("No map is checked in \"Get new maps\".", false);
}

static void ListInfo(const dlm::Snapshot& s)
{
	ImGui::TextColored(ui::kYellow, "About the map list");
	ImGui::TextUnformatted("This list is not live. It is our own copy of the maps on modifyapp.com, and we update it from time to time.");
	ImGui::Spacing();
	ImGui::TextUnformatted("New maps, new versions, ratings and download counts can take a while to show up here.");
	ImGui::Spacing();
	ImGui::TextUnformatted("\"Refresh list\" gets our latest copy. For the very newest maps, look on modifyapp.com.");
	if (!s.listDate.empty()) {
		ImGui::Spacing();
		ImGui::TextColored(kMuted, "Your list was made on %s%s.", s.listDate.substr(0, 10).c_str(), s.fromCache ? " (saved copy)" : "");
	}
}

// Where the install folder stands, in a few words.
static void FolderState(const char* path, bool confirmed, std::string& text, ImVec4& color, bool& ok)
{
	std::error_code ec;
	fs::path mods = dlm::U8Path(path);
	ok = false;
	if (path[0] == 0) { text = "Choose the folder where the maps go."; color = ui::kRed; }
	else if (fs::is_directory(mods, ec)) {
		ok = true;
		text = confirmed ? "Folder OK." : "Folder found by BakkesMod. Click \"Use this folder\" to confirm it.";
		color = confirmed ? ui::kGreen : ui::kYellow;
	}
	else if (fs::is_directory(mods.parent_path(), ec)) { ok = true; text = "This folder does not exist yet; it will be created."; color = ui::kYellow; }
	else { text = "This folder does not exist."; color = ui::kRed; }
}

void DLeveryMaps::RenderHeader(const dlm::Snapshot& s)
{
	const ImGuiStyle& st = ImGui::GetStyle();
	const float top = ImGui::GetCursorPosY();
	const float y = Heading("DLeveryMaps", 1.45f);
	ImGui::SameLine(0, 10);
	ImGui::SetCursorPosY(y);
	ImGui::TextColored(kMuted, "%s", plugin_version);

	// ---- the main buttons, at the right
	const int left = std::max(0, s.dailyLimit - s.today);
	const int n = s.scanned ? std::min(left, (int)picks_.size()) : left;
	const std::string next = left > 0 ? "Download next " + std::to_string(n) + (n == 1 ? " map" : " maps") + "###next" : "Done for today###next";
	auto width = [&](const char* t) { return ImGui::CalcTextSize(t, nullptr, true).x + st.FramePadding.x * 2; };
	const float total = s.busy ? width("Stop") + 40 : width("Refresh list") + st.ItemSpacing.x + std::max(150.f, width(next.c_str()));
	const float right = ImGui::GetWindowContentRegionMax().x - total;
	ImGui::SameLine();
	if (ImGui::GetCursorPosX() + 20 < right) ImGui::SameLine(right);
	ImGui::SetCursorPosY(top + (ImGui::GetTextLineHeight() * 1.45f - ImGui::GetFrameHeight()) / 2);
	if (s.busy) {
		if (ColoredButton("Stop", ui::kStop, ImVec2(width("Stop") + 40, 0))) mgr_.Cancel();
	} else {
		if (ImGui::Button("Refresh list")) {
			mgr_.StartScan();
			mode_ = 3; // show what there is to download
			lastClicked_ = -1;
			SaveSettings();
		}
		if (ImGui::IsItemHovered()) Tip("Gets our latest copy of the map list from DLeveryMaps.aidellm.com.");
		ImGui::SameLine();
		if (left > 0) {
			if (PrimaryButton(next.c_str(), ImVec2(std::max(150.f, width(next.c_str())), 0))) DownloadNext(s);
			if (ImGui::IsItemHovered())
				Tip("Downloads the maps checked in \"Get new maps\".\nLook at them there first: uncheck the ones you don't want, check others.");
		} else {
			ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
			ImGui::Button(next.c_str(), ImVec2(150, 0));
			ImGui::PopStyleColor();
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("Today's %d maps are done. More tomorrow!", s.dailyLimit);
		}
	}

	// ---- what is going on
	if (s.busy) ImGui::TextColored(ui::kGreen, "%s", s.status.c_str());
	else ImGui::TextColored(kMuted, "%s", s.status.empty() ? "Downloads the maps of modifyapp.com and installs each one in its own folder." : s.status.c_str());

	// ---- the install folder, only when it needs a look
	std::string text;
	ImVec4 color;
	bool ok;
	FolderState(pathBuf_, pathConfirmed_, text, color, ok);
	if (!ok || !pathConfirmed_) {
		ImGui::Spacing();
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(color, "%s", ok ? "Maps will go to:" : text.c_str());
		if (ok) {
			ImGui::SameLine();
			ImGui::TextUnformatted(pathBuf_);
			ImGui::SameLine();
			if (PrimaryButton("Use this folder")) ApplyPath();
		}
		ImGui::SameLine();
		if (ImGui::Button("Change it in Settings")) {
			topTab_ = 1;
			forceTab_ = true;
			SaveSettings();
		}
	}
	ImGui::Spacing();
}

// The upper part (tabs: Download, Settings, Duplicates, Log, About), then the maps, always on screen.
void DLeveryMaps::RenderTabs(const dlm::Snapshot& s)
{
	// Pictures nobody looked at for a while give their memory back.
	texturesLoadedThisFrame_ = 0;
	const double now = ImGui::GetTime();
	if (textures_.size() > 150)
		for (auto it = textures_.begin(); it != textures_.end();)
			it = now - it->second.lastUsed > 10 ? textures_.erase(it) : std::next(it);

	RenderTopTabs(s);
	ImGui::Spacing();
	RenderMapArea(s);
}

void DLeveryMaps::RenderTopTabs(const dlm::Snapshot& s)
{
	int errors = 0;
	for (auto& l : s.log) errors += l.error ? 1 : 0;
	struct Tab {
		std::string label;
		int id;
	};
	const Tab tabs[] = {
	    {"Download###t_dl", 0}, {"Settings###t_set", 1}, {"Duplicate maps###t_dup", 2},
	    {errors ? "Log (" + std::to_string(errors) + " errors)###t_log" : "Log###t_log", 3}, {"About###t_about", 4},
	    {"Hide  ^###t_hide", 5}};

	// Each window (the F4 one, and F2 > Plugins) has its own tab bar. A tab clicked in one becomes topTab_;
	// topTab_ set by the code (forceTab_) selects its tab for a few frames, the time the tab bar takes it.
	ImGuiStorage* store = ImGui::GetStateStorage();
	const ImGuiID shownKey = ImGui::GetID("shown_tab"), forceKey = ImGui::GetID("force_tab");
	const int shown = store->GetInt(shownKey, -1);
	if (shown < 0 || forceTab_) {
		store->SetInt(forceKey, 3);
		forceTab_ = false;
	}
	const int force = store->GetInt(forceKey, 0);

	// The panel: a tab bar on a rounded box of a fixed height, so the maps under it never jump.
	const float panelH = 190.f;
	const ImVec2 a = ImGui::GetCursorScreenPos();
	const float w = ImGui::GetContentRegionAvail().x;

	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14, 6));
	const bool bar = ImGui::BeginTabBar("top");
	ImGui::PopStyleVar();
	if (!bar) return;
	for (auto& t : tabs) {
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14, 6));
		const bool open = ImGui::BeginTabItem(t.label.c_str(), nullptr, force > 0 && t.id == topTab_ ? ImGuiTabItemFlags_SetSelected : 0);
		ImGui::PopStyleVar();
		if (!open) continue;
		if (force == 0 && shown >= 0 && t.id != shown && t.id != topTab_) {
			topTab_ = t.id;
			SaveSettings();
		}
		store->SetInt(shownKey, t.id);
		if (t.id != 5) {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, p.y - 4), ImVec2(a.x + w, p.y + panelH), ui::U32(ui::kPanel), 8);
			ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x, p.y - 4), ImVec2(a.x + w, p.y + panelH), ui::U32(ui::kLine), 8);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
			ImGui::BeginChild("toppanel", ImVec2(0, panelH), false, ImGuiWindowFlags_AlwaysUseWindowPadding);
			switch (t.id) {
			case 0: RenderDownloadTab(s); break;
			case 1: RenderSettingsTab(s); break;
			case 2: RenderDuplicates(s); break;
			case 3: RenderLog(s); break;
			default: RenderAbout(s); break;
			}
			ImGui::EndChild();
			ImGui::PopStyleVar();
		}
		ImGui::EndTabItem();
	}
	ImGui::EndTabBar();
	if (force > 0) store->SetInt(forceKey, force - 1);
}

// The maps: My maps, Favorites, Get new maps, All maps on the site.
void DLeveryMaps::RenderMapArea(const dlm::Snapshot& s)
{
	int favCount = 0, toGet = 0;
	for (auto& m : s.local) favCount += favorites_.count(m.name) ? 1 : 0;
	for (auto& m : s.maps) toGet += CanDownload(m.state) ? 1 : 0;
	const std::pair<std::string, int> views[] = {
	    {"My maps  " + std::to_string(s.local.size()), 0},
	    {"Favorites  " + std::to_string(favCount), 2},
	    {"Get new maps  " + std::to_string(toGet), 3},
	    {"All maps on the site", 1}};
	if (mode_ < 0 || mode_ > 3) mode_ = 0;

	// A row of big buttons, the selected one blue: the views of the maps.
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(16, 8));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f);
	for (int i = 0; i < 4; ++i) {
		if (i) ImGui::SameLine(0, 6);
		const bool on = mode_ == views[i].second;
		ImGui::PushStyleColor(ImGuiCol_Button, on ? kAccent : ui::kPanel);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? kAccent : ui::kLine);
		ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(1, 1, 1, 1) : kText);
		if (ImGui::Button((views[i].first + "###view" + std::to_string(i)).c_str()) && !on) {
			mode_ = views[i].second;
			lastClicked_ = -1;
			SaveSettings();
			if ((mode_ == 0 || mode_ == 2) && !s.busy) mgr_.StartLocalScan();
		}
		ImGui::PopStyleColor(3);
	}
	ImGui::PopStyleVar(2);
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	switch (mode_) {
	case 0: RenderLocalList(s, false); break;
	case 2: RenderLocalList(s, true); break;
	case 3: RenderSiteList(s, true); break;
	default: RenderSiteList(s, false); break;
	}
}

// A small grey title inside the upper panel.
static void Label(const char* text)
{
	ImGui::TextColored(kMuted, "%s", text);
}

void DLeveryMaps::RenderDownloadTab(const dlm::Snapshot& s)
{
	int have = 0, available = 0, failed = 0, updates = 0;
	for (auto& m : s.maps) {
		if (m.state == dlm::MapState::NoDownload || m.state == dlm::MapState::Duplicate || m.state == dlm::MapState::Blacklisted) continue;
		++available;
		if (IsInstalled(m.state)) ++have;
		if (m.state == dlm::MapState::Update) ++updates;
		if (m.state == dlm::MapState::Failed) ++failed;
	}
	if (s.scanned) {
		char overlay[96];
		snprintf(overlay, sizeof(overlay), "%d / %d maps installed", have, available);
		ImGui::ProgressBar(available ? have / float(available) : 0.f, ImVec2(-1, 0), overlay);
		ImGui::TextColored(kMuted, "Today:");
		ImGui::SameLine();
		ImGui::Text("%d of %d maps", s.today, s.dailyLimit);
		ImGui::SameLine(0, 24);
		ImGui::TextColored(kMuted, "This session:");
		ImGui::SameLine();
		ImGui::TextUnformatted(FormatBytes(s.sessionBytes).c_str());
		if (updates) {
			ImGui::SameLine(0, 24);
			ImGui::TextColored(ui::kYellow, "%d updates", updates);
		}
		if (failed) {
			ImGui::SameLine(0, 24);
			ImGui::TextColored(ui::kRed, "%d failed", failed);
		}
		ImGui::SameLine(0, 24);
		ImGui::TextColored(kMuted, "Map list of %s%s", s.listDate.substr(0, 10).c_str(), s.fromCache ? " (saved copy)" : "");
		ImGui::SameLine();
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered()) {
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(440);
			ListInfo(s);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	} else {
		ImGui::TextColored(kMuted, s.busy ? "Reading the map list..." : "Click \"Refresh list\" at the top to see the maps of modifyapp.com.");
	}
	ImGui::Spacing();

	// One map from its link
	Label("Download one map from its link");
	ImGui::PushItemWidth(std::min(460.f, ImGui::GetContentRegionAvail().x - 200));
	bool go = ImGui::InputTextWithHint("##link", "modifyapp.com/rocket-league/maps/...", linkBuf_, sizeof(linkBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::PopItemWidth();
	ImGui::SameLine();
	if (ImGui::Button("Paste")) strncpy_s(linkBuf_, ClipboardText().c_str(), _TRUNCATE);
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Copy a map's address in your browser, then click here");
	ImGui::SameLine();
	go = PrimaryButton("Download##link") || go;
	if (go) {
		DownloadLink(linkBuf_);
		if (linkOk_) linkBuf_[0] = 0;
	}
	if (!linkMsg_.empty()) ImGui::TextColored(linkOk_ ? ui::kGreen : ui::kYellow, "%s", linkMsg_.c_str());
	else ImGui::TextColored(kMuted, "Or open \"Get new maps\" below: check the maps you want, then click \"Download next\" at the top.");
}

void DLeveryMaps::RenderSettingsTab(const dlm::Snapshot& s)
{
	ImGui::Columns(2, "settingscols", false);
	static bool widthSet = false;
	if (!widthSet) {
		ImGui::SetColumnWidth(0, std::max(420.f, ImGui::GetWindowContentRegionWidth() * 0.55f));
		widthSet = true;
	}

	// ---- where to install
	Label("Install folder (your Rocket League mods folder)");
	ImGui::PushItemWidth(-1);
	if (ImGui::InputText("##path", pathBuf_, sizeof(pathBuf_), ImGuiInputTextFlags_EnterReturnsTrue)) ApplyPath();
	if (ImGui::IsItemDeactivatedAfterEdit()) ApplyPath();
	ImGui::PopItemWidth();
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
	{
		std::string text;
		ImVec4 color;
		bool ok;
		FolderState(pathBuf_, pathConfirmed_, text, color, ok);
		if (ok && !pathConfirmed_) {
			ImGui::SameLine();
			if (PrimaryButton("Use this folder")) ApplyPath();
		}
		ImGui::TextColored(color, "%s", text.c_str());
	}
	ImGui::Spacing();
	RenderBindSection();

	ImGui::NextColumn();

	// ---- downloads
	Label("Downloads (modifyapp.com allows 50 maps a day)");
	ImGui::PushItemWidth(200);
	if (ImGui::SliderInt("Parallel downloads", &workers_, 1, dlm::Manager::kMaxWorkers)) { mgr_.SetWorkers(workers_); SaveSettings(); }
	if (ImGui::BeginCombo("Download order", (reverse_ ? kReversed : kOrders)[order_])) {
		for (int i = 0; i < IM_ARRAYSIZE(kOrders); ++i) {
			if (ImGui::Selectable(kOrders[i], i == order_ && !reverse_)) SetOrder(i, false);
			if (ImGui::Selectable(kReversed[i], i == order_ && reverse_)) SetOrder(i, true);
		}
		ImGui::EndCombo();
	}
	ImGui::PopItemWidth();
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Which maps get checked first in \"Get new maps\"");
	if (ImGui::Checkbox("Re-download maps updated on the site", &updateInstalled_)) {
		mgr_.SetUpdateInstalled(updateInstalled_);
		SaveSettings();
	}
	ImGui::Columns(1);
}

void DLeveryMaps::RenderAbout(const dlm::Snapshot& s)
{
	ImGui::TextUnformatted("DLeveryMaps downloads the maps of modifyapp.com and installs each one in its own folder.");
	ImGui::TextColored(kMuted, "DLeveryMaps %s  -  By WeConnected from www.aidellm.com", plugin_version);
	if (ImGui::Button("Website")) OpenUrl("https://DLeveryMaps.aidellm.com");
	ImGui::SameLine();
	if (ImGui::Button("Plugin page on modifyapp.com")) OpenUrl("https://modifyapp.com/rocket-league/plugins/933");
	ImGui::Spacing();
	ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
	ListInfo(s);
	ImGui::PopTextWrapPos();
}

void DLeveryMaps::RenderDuplicates(const dlm::Snapshot& s)
{
	MutedWrapped("Two maps with the same file name make the game show \"Ambiguous package name\" when it starts. "
	             "Fix duplicates keeps one copy of each map file (the game's own files always win) and moves the others out of the game.");
	ImGui::Spacing();
	// Size of the duplicates folder, refreshed every 3 seconds.
	static double lastCheck = -10;
	static int dupFolders = 0;
	static uint64_t dupBytes = 0;
	std::error_code ec;
	const double now = ImGui::GetTime();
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
		if (ImGui::Button("Fix duplicates")) mgr_.StartFixDuplicates();
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Moves the extra copies to:\n%s\nConsole: dlm_fix_duplicates", dlm::PathToU8(mgr_.DuplicatesFolder()).c_str());
		if (dupFolders > 0) {
			ImGui::SameLine();
			if (ImGui::Button("Delete duplicates...")) ImGui::OpenPopup("Delete duplicates?");
		}
	}
	if (dupFolders > 0) {
		ImGui::SameLine();
		if (ImGui::Button("Open duplicates folder"))
			ShellExecuteW(nullptr, L"open", mgr_.DuplicatesFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(kMuted, "%d folders moved out, %s", dupFolders, FormatBytes(dupBytes).c_str());
	} else {
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(kMuted, "No duplicates moved out.");
	}
	if (ImGui::BeginPopupModal("Delete duplicates?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::Text("Permanently delete %d duplicate map folders (%s)?", dupFolders, FormatBytes(dupBytes).c_str());
		ImGui::TextUnformatted(dlm::PathToU8(mgr_.DuplicatesFolder()).c_str());
		ImGui::TextColored(kMuted, "They stay marked as duplicates, so they will not be downloaded again.");
		if (ColoredButton("Delete", ui::kStop, ImVec2(120, 0))) {
			mgr_.StartDeleteDuplicates();
			lastCheck = -10;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
}

void DLeveryMaps::RenderLog(const dlm::Snapshot& s)
{
	if (ImGui::SmallButton("Clear the log")) mgr_.ClearLog();
	ImGui::BeginChild("log", ImVec2(0, 0), false);
	for (auto& l : s.log) {
		if (l.error) ImGui::TextColored(ui::kRed, "%s", l.text.c_str());
		else ImGui::TextUnformatted(l.text.c_str());
	}
	static size_t lastCount = 0;
	if (s.log.size() != lastCount) {
		ImGui::SetScrollHereY(1.0f);
		lastCount = s.log.size();
	}
	ImGui::EndChild();
}

// The right end of a list's title line: search, sort and Cards / List. True when the sort changed.
bool DLeveryMaps::Toolbar(float y, const char* const* orders, const char* const* reversed, int n, int& order, bool& reverse)
{
	const ImGuiStyle& st = ImGui::GetStyle();
	const float searchW = 230, sortW = 200;
	const float cardsW = ImGui::CalcTextSize("Cards").x + st.FramePadding.x * 2, listW = ImGui::CalcTextSize("List").x + st.FramePadding.x * 2;
	const float picsW = layout_ == 1 ? ImGui::GetFrameHeight() + ImGui::CalcTextSize("Pictures").x + st.ItemInnerSpacing.x + st.ItemSpacing.x : 0;
	const float total = searchW + sortW + cardsW + listW + st.ItemSpacing.x * 2 + 1 + picsW;
	const float right = ImGui::GetWindowContentRegionMax().x - total;
	ImGui::SameLine();
	if (ImGui::GetCursorPosX() + 20 < right) {
		ImGui::SameLine(right);
		ImGui::SetCursorPosY(y - st.FramePadding.y);
	} else {
		ImGui::NewLine();
	}
	ImGui::PushItemWidth(searchW);
	ImGui::InputTextWithHint("##search", "Search: name, creator, .upk", filterBuf_, sizeof(filterBuf_));
	ImGui::PopItemWidth();
	ImGui::SameLine();
	bool changed = false;
	ImGui::PushItemWidth(sortW);
	if (ImGui::BeginCombo("##sort", (std::string("Sort: ") + (reverse ? reversed : orders)[order]).c_str())) {
		for (int i = 0; i < n; ++i) {
			if (ImGui::Selectable(orders[i], i == order && !reverse)) { order = i; reverse = false; changed = true; }
			if (ImGui::Selectable(reversed[i], i == order && reverse)) { order = i; reverse = true; changed = true; }
		}
		ImGui::EndCombo();
	}
	ImGui::PopItemWidth();
	ImGui::SameLine();
	for (int i = 0; i < 2; ++i) {
		if (i) ImGui::SameLine(0, 1);
		const bool on = layout_ == i;
		if (on) {
			ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccent);
		}
		if (ImGui::Button(i ? "List" : "Cards") && !on) {
			layout_ = i;
			lastClicked_ = -1;
			SaveSettings();
		}
		if (on) ImGui::PopStyleColor(2);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip(i ? "A table with every detail" : "Big pictures");
	}
	if (layout_ == 1) {
		ImGui::SameLine();
		if (ImGui::Checkbox("Pictures", &showPictures_)) SaveSettings();
	}
	return changed;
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
	ImU32 col = on ? IM_COL32(255, 200, 40, 255) : (hover ? IM_COL32(255, 220, 120, 255) : IM_COL32(170, 175, 190, 255));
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

// The right-click menu of one of the player's maps (also its "More" button).
void DLeveryMaps::LocalMenu(const dlm::LocalMap& m, const std::string& title, bool fav, const dlm::Snapshot& s, bool& play)
{
	ImGui::TextColored(kMuted, "%s", title.c_str());
	ImGui::Separator();
	if (ImGui::MenuItem("Play in freeplay")) play = true;
	if (m.update && m.id > 0 && ImGui::MenuItem("Update this map")) mgr_.StartDownload({m.id});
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
		ImGui::TextColored(kMuted, "Not from modifyapp.com: no link to share");
	}
	if (!m.fileName.empty() && ImGui::MenuItem(("Copy the file name (" + m.fileName + ")").c_str())) CopyText(m.fileName, "File name");
	if (ImGui::MenuItem("Open its folder")) {
		fs::path p = dlm::U8Path(pathBuf_) / dlm::U8Path(m.name);
		if (fs::is_directory(p)) ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		else ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + p.wstring() + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
	}
	if (s.busy) return;
	ImGui::Separator();
	if (m.id > 0) {
		if (ImGui::MenuItem("Delete & blacklist")) {
			mgr_.StartDelete({{m.id, m.name, title}}, true);
			localSel_.erase(m.name);
			ShowBubble("Deleted and blacklisted: " + title, true);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Deletes it now and never downloads it again.\nFor maps that crash or that you don't like.");
	}
	if (ImGui::MenuItem("Delete...")) {
		pendingDelete_ = {{{m.id, m.name, title}, m.bytes}};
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

void DLeveryMaps::RenderLocalList(const dlm::Snapshot& s, bool favoritesOnly)
{
	const ImVec4 grey = kMuted, purple = ui::kPurple, yellow = ui::kYellow;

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
	int count = 0;
	for (int i = 0; i < (int)s.local.size(); ++i) {
		auto& m = s.local[i];
		if (favoritesOnly && !favorites_.count(m.name)) continue;
		total += m.bytes;
		++count;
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

	// ---- title line: name, numbers, search, sort, Cards / List
	{
		const float y = Heading(favoritesOnly ? "Favorites" : "My maps");
		Chip(y, "Maps", std::to_string(count));
		Chip(y, "On disk", FormatBytes(total));
		if (!filter.empty()) Chip(y, "Found", std::to_string(rows.size()), ui::kAccentHi);
		HelpMark(y, favoritesOnly ? "The maps you starred. Click the star on a map's picture to add or remove it.\n\n"
		                            "Double-click a map (or click Play) to play it in freeplay. Right-click it for more."
		                          : "Every map in your mods folder.\n\n"
		                            "Double-click a map (or click Play) to play it in freeplay.\n"
		                            "Click to select it, Ctrl-click to add one, Shift-click for a range.\n"
		                            "Click the star to add it to your favorites. Right-click it, or click More, to share, delete or blacklist it.\n\n"
		                            "Search also finds the map's file name (.upk / .udk).");
		if (Toolbar(y, kLocalOrders, kLocalReversed, IM_ARRAYSIZE(kLocalOrders), localOrder_, localReverse_)) {
			lastClicked_ = -1;
			SaveSettings();
		}
	}

	// ---- what to do with the selection, or the folder buttons
	if (!localSel_.empty()) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(ui::kAccentHi, "%d selected", (int)localSel_.size());
		bool allFav = true;
		for (auto& n : localSel_) allFav &= favorites_.count(n) > 0;
		ImGui::SameLine(0, 14);
		if (ImGui::Button(allFav ? "Remove from favorites" : "Add to favorites")) {
			for (auto& n : localSel_) SetFavorite(n, !allFav);
			ShowBubble(allFav ? "Removed from favorites" : "Added to favorites", true);
		}
		if (!s.busy) {
			ImGui::SameLine();
			if (ImGui::Button("Delete...")) {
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
				if (ImGui::Button(anyBlack ? "Remove from blacklist" : "Blacklist")) mgr_.StartBlacklist(ids, !anyBlack);
				if (ImGui::IsItemHovered() && !anyBlack) ImGui::SetTooltip("Keeps the files, but DLeveryMaps never updates or re-downloads them.");
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear selection")) localSel_.clear();
	} else {
		if (!s.busy && ImGui::Button("Read the folder again")) mgr_.StartLocalScan();
		if (!s.busy) ImGui::SameLine();
		if (ImGui::Button("Open mods folder")) ShellExecuteW(nullptr, L"open", dlm::U8Path(pathBuf_).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}
	ImGui::Spacing();

	if (!s.localScanned) {
		ImGui::TextColored(grey, s.busy ? "Reading your mods folder..." : "Click \"Read the folder again\" to list the maps in your mods folder.");
		return;
	}
	if (s.local.empty()) {
		ImGui::TextColored(grey, "No maps in this mods folder yet. Open \"Get new maps\" to download some.");
		return;
	}
	if (favoritesOnly && count == 0) {
		ImGui::Spacing();
		ImGui::TextColored(yellow, "No favorites yet.");
		ImGui::TextColored(grey, "In \"My maps\", click the star on a map's picture, or right-click it > Add to favorites.");
		return;
	}
	if (rows.empty()) {
		ImGui::TextColored(grey, "No map matches your search.");
		return;
	}

	int clickedRow = -1, playRow = -1;
	if (layout_ == 0) {
		// ---- cards
		CardGrid(favoritesOnly ? "favgrid" : "grid", (int)rows.size(), [&](int r, const CardPlace& c) {
			auto& m = s.local[rows[r]];
			const dlm::LocalKey& k = keys[rows[r]];
			const std::string& title = k.map.title;
			const bool fav = favorites_.count(m.name) > 0;
			ImGui::PushID(m.name.c_str());
			dlm::ThumbSource src;
			const std::string key = LocalKey(m, src);
			std::vector<CardProp> props = {
			    {"Creator", !k.map.author.empty() ? k.map.author : (m.id == 0 ? "You (not from the site)" : "..."), k.map.author.empty() ? kMuted : kText},
			    {"Rating", k.onSite ? RatingText(k.map.rating, k.map.votes) : "-", k.map.votes ? ui::kYellow : kMuted},
			    {"Played", k.plays ? (k.plays == 1 ? std::string("Once") : std::to_string(k.plays) + " times") : "Never", k.plays ? kText : kMuted},
			    {"Size", FormatBytes(m.bytes), kText}};
			CardHit h = DrawCard(c, ThumbTexture(key, src), title, props, localSel_.count(m.name) > 0, [&] {
				float x = c.p.x + 8;
				if (m.update) x += Badge(ImVec2(x, c.p.y + 8), "Update", ui::kYellow) + 6;
				if (m.blacklisted) x += Badge(ImVec2(x, c.p.y + 8), "Blacklisted", ui::kPurple) + 6;
				if (m.id == 0) Badge(ImVec2(x, c.p.y + 8), "Your own map", kMuted);
				const ImVec2 sp(c.p.x + c.w - 32, c.p.y + 8);
				ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(sp.x + 10, sp.y + 11), 15, IM_COL32(8, 12, 24, 200));
				ImGui::SetCursorScreenPos(sp);
				if (StarButton(fav)) {
					SetFavorite(m.name, !fav);
					ShowBubble(fav ? "Removed from favorites" : "Added to favorites", true);
				}
			});
			if (h.clicked) clickedRow = r;
			if (h.doubleClicked) playRow = r;
			if (h.hovered) ImGui::SetTooltip("%s\n%s\nDouble-click to play. Right-click for more.", title.c_str(), m.fileName.c_str());
			if (ColoredButton("Play", ui::kPlay, ImVec2(80, 0))) playRow = r;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open this map in freeplay");
			if (m.update && m.id > 0 && !s.busy) {
				ImGui::SameLine();
				if (ImGui::Button("Update")) mgr_.StartDownload({m.id});
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("modifyapp.com has a newer file%s%s", m.newVersion.empty() ? "" : ": ", m.newVersion.c_str());
			}
			if (MoreButton(c, h.footerY) || h.rightClicked) ImGui::OpenPopup("ctx");
			if (ImGui::BeginPopup("ctx")) {
				bool play = false;
				LocalMenu(m, title, fav, s, play);
				if (play) playRow = r;
				ImGui::EndPopup();
			}
			ImGui::PopID();
		});
	} else {
		// ---- table
		const float thumbW = 128, thumbH = 72;
		const float lineH = ImGui::GetTextLineHeightWithSpacing();
		const float rowH = showPictures_ ? thumbH : lineH * 2;
		BeginTable(favoritesOnly ? "favs" : "yours",
		           {{"", showPictures_ ? thumbW + 16 : 8}, {"", 70}, {"Map", 280}, {"Rating", 85}, {"Downloads", 85}, {"Played", 70},
		            {"Map file (.upk)", 190}, {"Creator", 140}, {"Date", 95}, {"Size", 80}, {"Link (click to copy)", 215}}, showPictures_);

		ImGuiListClipper clipper((int)rows.size(), rowH + ImGui::GetStyle().ItemSpacing.y);
		while (clipper.Step()) {
			for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
				auto& m = s.local[rows[r]];
				const dlm::LocalKey& k = keys[rows[r]];
				const std::string& title = k.map.title;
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
				if (ImGui::Selectable(title.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
					clickedRow = r;
					if (ImGui::IsMouseDoubleClicked(0)) playRow = r;
				}
				if (ImGui::BeginPopupContextItem("ctx")) {
					bool play = false;
					LocalMenu(m, title, fav, s, play);
					if (play) playRow = r;
					ImGui::EndPopup();
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Double-click to play\n%s", m.mapFile.c_str());
				if (title != m.name) ImGui::TextColored(grey, "%s", m.name.c_str());
				ImGui::NextColumn();

				// rating, downloads, times played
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
				if (!k.map.author.empty()) ImGui::TextUnformatted(k.map.author.c_str());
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
	}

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

static ImVec4 StateColor(dlm::MapState st)
{
	switch (st) {
	case dlm::MapState::Installed:
	case dlm::MapState::Done: return ui::kGreen;
	case dlm::MapState::Failed:
	case dlm::MapState::NoDownload: return ui::kRed;
	case dlm::MapState::Update:
	case dlm::MapState::Downloading:
	case dlm::MapState::Extracting:
	case dlm::MapState::Queued: return ui::kYellow;
	case dlm::MapState::Blacklisted: return ui::kPurple;
	default: return kMuted;
	}
}

// The right-click menu of a map on the site (also its "More" button).
void DLeveryMaps::SiteMenu(const dlm::MapEntry& m, const dlm::Snapshot& s, const dlm::LocalMap* own)
{
	ImGui::TextColored(kMuted, "%s", m.title.c_str());
	ImGui::Separator();
	if (ImGui::MenuItem("Share: copy the map's link")) CopyText(dlm::MapPageUrl(m.id), "Link");
	if (!m.url.empty() && ImGui::MenuItem("Copy the direct download link")) CopyText(m.url, "Download link");
	if (ImGui::MenuItem("Open on modifyapp.com")) OpenUrl(dlm::MapPageUrl(m.id));
	if (own && ImGui::MenuItem(("Copy the file name (" + own->fileName + ")").c_str())) CopyText(own->fileName, "File name");
	if (CanDownload(m.state) && !s.waiting.count(m.id) && ImGui::MenuItem(m.state == dlm::MapState::Update ? "Update this map" : "Download this map"))
		DownloadOne(m, s);
	if (m.diskBytes > 0 && ImGui::MenuItem("Open its folder"))
		ShellExecuteW(nullptr, L"open", (dlm::U8Path(pathBuf_) / dlm::U8Path(m.folder)).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	if (s.busy) return;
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

// picking: "Get new maps", the maps that can be downloaded, with the next ones checked. Otherwise every map on the site.
void DLeveryMaps::RenderSiteList(const dlm::Snapshot& s, bool picking)
{
	const ImVec4 red = ui::kRed, yellow = ui::kYellow, grey = kMuted, purple = ui::kPurple;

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

	int have = 0, available = 0;
	for (auto& m : s.maps) {
		if (m.state == dlm::MapState::NoDownload || m.state == dlm::MapState::Duplicate || m.state == dlm::MapState::Blacklisted) continue;
		++available;
		if (IsInstalled(m.state)) ++have;
	}

	// ---- title line
	{
		const float y = Heading(picking ? "Get new maps" : "All maps on the site");
		if (s.scanned) {
			Chip(y, "Installed", std::to_string(have) + " of " + std::to_string(available));
			if (picking) Chip(y, "Today", std::to_string(s.today) + " of " + std::to_string(s.dailyLimit));
			else Chip(y, "Shown", std::to_string(rows.size()));
			if (!picking && s.blacklisted > 0) Chip(y, "Blacklisted", std::to_string(s.blacklisted), purple);
			Chip(y, "List of", s.listDate.substr(0, 10) + (s.fromCache ? " (saved)" : ""), kMuted);
		}
		ImGui::SameLine(0, 14);
		ImGui::SetCursorPosY(y);
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered()) {
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(440);
			ImGui::TextUnformatted(picking ? "The maps you don't have yet. The next ones are checked for you: uncheck the ones you don't want, "
			                                 "check others, then click \"Download\". Double-click a map to get just that one."
			                               : "Every map on modifyapp.com. Click a map to select it (Shift-click: a range), double-click it to "
			                                 "download it. Right-click it, or click More, to share or blacklist it.");
			ImGui::Spacing();
			ListInfo(s);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
		int order = order_;
		bool reverse = reverse_;
		if (Toolbar(y, kOrders, kReversed, IM_ARRAYSIZE(kOrders), order, reverse)) SetOrder(order, reverse);
	}

	if (!s.scanned) {
		ImGui::Spacing();
		ImGui::TextColored(grey, s.busy ? "Reading the map list..." : "Click \"Refresh list\" at the top to list every map on modifyapp.com.");
		return;
	}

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

		// The big dashed box: what "Download" will do.
		std::string title, sub;
		ImVec4 color = ui::kAccentHi;
		const bool can = !s.busy && left > 0 && checked > 0;
		if (s.busy) {
			title = "Downloading...";
			sub = s.status;
			color = ui::kGreen;
		} else if (left == 0) {
			title = "Today's " + std::to_string(s.dailyLimit) + " maps are done";
			sub = "Come back tomorrow for more. You can still look through the list.";
			color = yellow;
		} else if (checked == 0) {
			title = "No map checked";
			sub = "Check the maps you want below, or click \"Check the next " + std::to_string(left) + "\".";
			color = kMuted;
		} else {
			const int n = std::min(checked, left);
			title = "Download " + std::to_string(n) + (n == 1 ? " map" : " maps");
			sub = std::to_string(checked) + " checked, " + FormatBytes(bytes) + ". " + std::to_string(left) + " left for today.";
			if (checked > left) sub += " Only the first " + std::to_string(left) + " today, the others wait for tomorrow.";
			else sub += " Uncheck the ones you don't want.";
		}
		const ImGuiStyle& st = ImGui::GetStyle();
		const std::string checkNext = "Check the next " + std::to_string(left) + "###checknext";
		const float bw1 = ImGui::CalcTextSize(checkNext.c_str(), nullptr, true).x + st.FramePadding.x * 2,
		            bw2 = ImGui::CalcTextSize("Uncheck all").x + st.FramePadding.x * 2, rightW = bw1 + bw2 + st.ItemSpacing.x + 28;
		const float lineH = ImGui::GetTextLineHeight(), h = lineH * 2 + 22, w = ImGui::GetContentRegionAvail().x;
		const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
		ImGui::InvisibleButton("banner", ImVec2(std::max(50.f, w - rightW), h));
		const bool hover = can && ImGui::IsItemHovered();
		if (can && ImGui::IsItemClicked(0)) DownloadNext(s);
		if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		ImDrawList* dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(a, b, ui::U32(color, hover ? 0.14f : 0.06f), 8);
		DashedRect(a, b, ui::U32(color, 0.8f));
		dl->AddText(ImVec2(a.x + 16, a.y + 10), ui::U32(color), (can ? "v  " + title : title).c_str());
		dl->AddText(ImVec2(a.x + 16, a.y + 12 + lineH), ui::U32(kMuted), Fit(sub, w - rightW - 20).c_str());
		ImGui::SetCursorScreenPos(ImVec2(b.x - rightW + 14, a.y + (h - ImGui::GetFrameHeight()) / 2));
		if (ImGui::Button(checkNext.c_str())) {
			pickSkip_.clear();
			pickExtra_.clear();
			picksFor_.clear(); // made again on the next frame
		}
		ImGui::SameLine();
		if (ImGui::Button("Uncheck all"))
			for (auto& m : s.maps)
				if (CanDownload(m.state)) SetPick(m.id, false);
		ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + st.ItemSpacing.y));

		ImGui::Spacing();
		if (rows.empty()) {
			ImGui::TextColored(yellow, filter.empty() ? "You have every map that can be downloaded." : "No map to download matches your search.");
			return;
		}
	} else {
		ImGui::PushItemWidth(150);
		if (ImGui::Combo("##view", &view_, kViews, IM_ARRAYSIZE(kViews))) SaveSettings();
		ImGui::PopItemWidth();
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Which maps to show");
		ImGui::SameLine(0, 14);
		if (ImGui::Button("Select shown"))
			for (int r : rows) selected_.insert(s.maps[r].id);
		if (!selected_.empty()) {
			ImGui::SameLine();
			if (ImGui::Button("Clear selection")) selected_.clear();
			ImGui::SameLine(0, 14);
			ImGui::TextColored(ui::kAccentHi, "%d selected", (int)selected_.size());
		}
		if (!s.busy && !selected_.empty()) {
			ImGui::SameLine(0, 14);
			if (s.today < s.dailyLimit) {
				if (PrimaryButton("Download selected")) {
					if (!pathConfirmed_) ApplyPath();
					mgr_.StartDownload(std::vector<int>(selected_.begin(), selected_.end()));
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Up to %d more maps today", s.dailyLimit - s.today);
				ImGui::SameLine();
			}
			if (ImGui::Button("Delete...")) {
				pendingDelete_.clear();
				for (int id : selected_) pendingDelete_.push_back({{id, byId[id]->folder, byId[id]->title}, byId[id]->diskBytes});
				openDeletePopup_ = true;
			}
			if ((int)selected_.size() > selBlack) {
				ImGui::SameLine();
				if (ImGui::Button("Blacklist")) mgr_.StartBlacklist(std::vector<int>(selected_.begin(), selected_.end()), true);
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the files, but these maps are never downloaded again.");
			}
			if (selBlack > 0) {
				ImGui::SameLine();
				if (ImGui::Button("Remove from blacklist")) mgr_.StartBlacklist(std::vector<int>(selected_.begin(), selected_.end()), false);
			}
		}
		ImGui::Spacing();
		if (rows.empty()) {
			ImGui::TextColored(grey, "No map here.");
			return;
		}
	}

	const dlm::LocalMap* play = nullptr;
	int clickedRow = -1, downloadRow = -1;
	if (layout_ == 0) {
		// ---- cards
		CardGrid(picking ? "togetgrid" : "allgrid", (int)rows.size(), [&](int r, const CardPlace& c) {
			auto& m = s.maps[rows[r]];
			ImGui::PushID(m.id);
			bool sel = (picking ? picks_ : selected_).count(m.id) > 0;
			auto own = mine.find(m.id);
			const dlm::LocalMap* ownMap = own == mine.end() ? nullptr : own->second;
			const uint64_t size = m.diskBytes ? m.diskBytes : m.zipBytes;
			const bool waiting = s.waiting.count(m.id) > 0;
			std::vector<CardProp> props = {
			    {"Creator", m.author.empty() ? "-" : m.author, kText},
			    {"Rating", RatingText(m.rating, m.votes), m.votes ? ui::kYellow : kMuted},
			    {"Downloads", Thousands(m.downloads), kText},
			    {"Size", size ? FormatBytes(size) : "-", kText}};
			dlm::ThumbSource src;
			src.imageUrl = m.image;
			CardHit h = DrawCard(c, ThumbTexture(std::to_string(m.id), src), m.title, props, sel, [&] {
				ImGui::SetCursorScreenPos(ImVec2(c.p.x + 8, c.p.y + 8));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.03f, 0.05f, 0.1f, 0.85f));
				if (ImGui::Checkbox("##sel", &sel)) clickedRow = r;
				ImGui::PopStyleColor();
				if (ImGui::IsItemHovered()) ImGui::SetTooltip(picking ? "Download it with the others" : "Select it");
				if (!(picking && m.state == dlm::MapState::Pending && !waiting))
					Badge(ImVec2(c.p.x + c.w - 8, c.p.y + 8), waiting ? "Waiting" : dlm::StateName(m.state), waiting ? yellow : StateColor(m.state), true);
			});
			if (h.clicked) clickedRow = r;
			if (h.doubleClicked) downloadRow = r;
			if (h.hovered) {
				std::string tip = m.title;
				if (!m.author.empty()) tip += "\nby " + m.author;
				if (m.state == dlm::MapState::Update)
					tip += "\nVersion " + (m.installedVersion.empty() ? "" : m.installedVersion + " -> ") + m.version;
				else if (!m.version.empty()) tip += "\nVersion " + m.version;
				if (!m.error.empty()) tip += "\n" + m.error;
				if (CanDownload(m.state)) tip += "\nDouble-click to download it.";
				tip += "\nRight-click for more.";
				ImGui::SetTooltip("%s", tip.c_str());
			}

			const float moreW = ImGui::CalcTextSize("More  >").x + ImGui::GetStyle().FramePadding.x * 2;
			if (m.state == dlm::MapState::Downloading) {
				std::string ov = FormatBytes(m.bytesDone) + (m.bytesTotal ? " / " + FormatBytes(m.bytesTotal) : "");
				ImGui::ProgressBar(m.bytesTotal ? m.bytesDone / float(m.bytesTotal) : 0.f, ImVec2(c.w - 2 * kCardPad - moreW - 8, 0), ov.c_str());
			} else if (waiting) {
				ImGui::AlignTextToFramePadding();
				ImGui::TextColored(yellow, "Waiting for its turn");
			} else {
				bool any = false;
				if (CanDownload(m.state)) {
					if (PrimaryButton(m.state == dlm::MapState::Update ? "Update" : "Download", ImVec2(100, 0))) {
						DownloadOne(m, s);
						ShowBubble(linkMsg_, linkOk_);
					}
					any = true;
				}
				if (IsInstalled(m.state) && ownMap) {
					if (any) ImGui::SameLine();
					if (ColoredButton("Play", ui::kPlay, ImVec2(80, 0))) play = ownMap;
					any = true;
				}
				if (!any) {
					ImGui::AlignTextToFramePadding();
					ImGui::TextColored(m.state == dlm::MapState::Duplicate ? grey : StateColor(m.state), "%s",
					                   Fit(m.error.empty() ? dlm::StateName(m.state) : m.error, c.w - 2 * kCardPad - moreW - 8).c_str());
				}
			}
			if (MoreButton(c, h.footerY) || h.rightClicked) ImGui::OpenPopup("ctx");
			if (ImGui::BeginPopup("ctx")) {
				SiteMenu(m, s, ownMap);
				ImGui::EndPopup();
			}
			ImGui::PopID();
		});
	} else {
		// ---- table
		const float thumbW = 128, thumbH = 72;
		const float lineH = ImGui::GetTextLineHeightWithSpacing();
		const float rowH = showPictures_ ? thumbH : lineH * 2;
		BeginTable(picking ? "toget" : "maps",
		           {{"", showPictures_ ? thumbW + 45 : 35}, {"Status", 165}, {"Map", 270}, {"Rating", 85}, {"Downloads", 85},
		            {"Map file (.upk)", 165}, {"Creator", 140}, {"Date", 95}, {"Size", 80}, {"Link (click to copy)", 215}}, showPictures_);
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
				auto own = mine.find(m.id);
				if (m.state == dlm::MapState::Downloading) {
					std::string ov = FormatBytes(m.bytesDone) + (m.bytesTotal ? " / " + FormatBytes(m.bytesTotal) : "");
					ImGui::ProgressBar(m.bytesTotal ? m.bytesDone / float(m.bytesTotal) : 0.f, ImVec2(-1, 0), ov.c_str());
				} else if (s.waiting.count(m.id)) {
					ImGui::TextColored(yellow, "Waiting");
				} else {
					ImGui::TextColored(StateColor(m.state), "%s", dlm::StateName(m.state));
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
					SiteMenu(m, s, own == mine.end() ? nullptr : own->second);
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
	}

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
	const ImVec4 grey = kMuted, yellow = ui::kYellow;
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
	} else if (ColoredButton("Delete", ui::kStop, ImVec2(120, 0))) {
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
