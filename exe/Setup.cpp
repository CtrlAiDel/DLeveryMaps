// DLeveryMaps Setup: copies the plugin into BakkesMod (%APPDATA%\bakkesmod\bakkesmod)
// and asks where Rocket League's TAGame\CookedPCConsole\mods folder is.
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <tlhelp32.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "resource.h"

namespace fs = std::filesystem;

static const wchar_t* kTitle = L"DLeveryMaps Setup";
enum { ID_EDIT = 100, ID_BROWSE = 101 };

static HINSTANCE g_inst;
static HWND g_wnd, g_edit, g_browse, g_ok, g_cancel;
static int g_dpi = 96;
static HFONT g_fBody, g_fSmall, g_fLabel, g_fTitle, g_fDone, g_fIcon, g_fIconBig;
static HBRUSH g_footerBrush;
static HICON g_icon;
static bool g_done, g_editFocus, g_update;
static fs::path g_bm;          // %APPDATA%\bakkesmod\bakkesmod
static fs::path g_installed;   // mods folder written at install

static const COLORREF cText = RGB(17, 24, 39), cGray = RGB(107, 114, 128), cLine = RGB(229, 231, 235),
                      cFooter = RGB(249, 250, 251), cBorder = RGB(209, 213, 219), cBlue = RGB(37, 99, 235),
                      cGreen = RGB(22, 163, 74), cOrange = RGB(217, 119, 6), cRed = RGB(220, 38, 38);

static int S(int v) { return MulDiv(v, g_dpi, 96); }

// ------------------------------------------------------------------ helpers

static std::wstring Lower(std::wstring s)
{
	CharLowerBuffW(s.data(), (DWORD)s.size());
	return s;
}

static std::wstring FromU8(const std::string& s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring w(n, 0);
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
	return w;
}

static std::string ToU8(const std::wstring& w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s(n, 0);
	WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
	return s;
}

static std::string ReadAll(const fs::path& p)
{
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

static bool IsDir(const fs::path& p)
{
	std::error_code ec;
	return !p.empty() && fs::is_directory(p, ec);
}

static fs::path Trimmed(std::wstring s)
{
	while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
	while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(0, 1);
	while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
	return fs::path(s).make_preferred();
}

static std::wstring EditText()
{
	std::wstring s(GetWindowTextLengthW(g_edit) + 1, 0);
	s.resize(GetWindowTextW(g_edit, s.data(), (int)s.size()));
	return s;
}

static bool RocketLeagueRunning()
{
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE) return false;
	PROCESSENTRY32W pe{sizeof(pe)};
	bool found = false;
	for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe))
		found = _wcsicmp(pe.szExeFile, L"RocketLeague.exe") == 0;
	CloseHandle(snap);
	return found;
}

// A folder the user picked, turned into the mods folder when they picked the game or CookedPCConsole.
static fs::path ToModsFolder(fs::path p)
{
	if (IsDir(p / L"TAGame" / L"CookedPCConsole")) return p / L"TAGame" / L"CookedPCConsole" / L"mods";
	if (Lower(p.filename().wstring()) == L"cookedpcconsole") return p / L"mods";
	if (Lower(p.filename().wstring()) == L"tagame" && IsDir(p / L"CookedPCConsole")) return p / L"CookedPCConsole" / L"mods";
	return p;
}

// ------------------------------------------------------------------ detection

static std::vector<fs::path> SteamLibraries()
{
	std::vector<fs::path> libs;
	wchar_t buf[MAX_PATH * 2];
	DWORD size = sizeof(buf);
	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS ||
	    (size = sizeof(buf), RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", RRF_RT_REG_SZ,
	                                      nullptr, buf, &size) == ERROR_SUCCESS)) {
		fs::path steam = fs::path(buf).make_preferred();
		libs.push_back(steam);
		// "path"		"D:\\SteamLibrary"
		std::string vdf = ReadAll(steam / L"steamapps" / L"libraryfolders.vdf");
		for (size_t pos = 0; (pos = vdf.find("\"path\"", pos)) != std::string::npos;) {
			size_t a = vdf.find('"', pos + 6), b = a == std::string::npos ? a : vdf.find('"', a + 1);
			while (b != std::string::npos && vdf[b - 1] == '\\' && vdf[b - 2] != '\\') b = vdf.find('"', b + 1);
			if (b == std::string::npos) break;
			std::string v = vdf.substr(a + 1, b - a - 1), out;
			for (size_t i = 0; i < v.size(); i++) {
				if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == '\\') i++;
				out += v[i];
			}
			libs.push_back(fs::path(FromU8(out)).make_preferred());
			pos = b + 1;
		}
	}
	return libs;
}

static std::vector<fs::path> EpicInstalls()
{
	std::vector<fs::path> out;
	std::error_code ec;
	for (auto& e : fs::directory_iterator(L"C:\\ProgramData\\Epic\\EpicGamesLauncher\\Data\\Manifests", ec)) {
		if (Lower(e.path().extension().wstring()) != L".item") continue;
		std::string j = ReadAll(e.path());
		size_t k = j.find("\"InstallLocation\"");
		if (k == std::string::npos) continue;
		size_t a = j.find('"', j.find(':', k)), b = j.find('"', a + 1);
		if (a == std::string::npos || b == std::string::npos) continue;
		std::string v = j.substr(a + 1, b - a - 1), p;
		for (size_t i = 0; i < v.size(); i++) {
			if (v[i] == '\\' && i + 1 < v.size() && (v[i + 1] == '\\' || v[i + 1] == '/')) i++;
			p += v[i];
		}
		out.push_back(fs::path(FromU8(p)).make_preferred());
	}
	return out;
}

static std::string SettingValue(const fs::path& file, const std::string& key)
{
	std::ifstream in(file);
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.rfind(key + "=", 0) == 0) return line.substr(key.size() + 1);
	}
	return {};
}

static fs::path DetectModsFolder()
{
	// 1. What the plugin already uses
	std::string saved = SettingValue(g_bm / L"data" / L"DLeveryMaps" / L"settings.txt", "install_path");
	if (!saved.empty() && IsDir(fs::path(FromU8(saved)).parent_path())) return fs::path(FromU8(saved)).make_preferred();
	// 2. Workshop Map Loader's folder
	std::ifstream cfg(g_bm / L"data" / L"WorkshopMapLoader" / L"workshopmaploader.cfg");
	std::string line;
	while (std::getline(cfg, line)) {
		if (line.rfind("MapsFolderPath", 0) != 0) continue;
		size_t a = line.find('"'), b = line.rfind('"');
		if (a != std::string::npos && b > a) {
			fs::path p = fs::path(FromU8(line.substr(a + 1, b - a - 1))).make_preferred();
			if (IsDir(p)) return p;
		}
	}
	// 3. Steam and Epic installs
	for (auto& lib : SteamLibraries()) {
		fs::path c = lib / L"steamapps" / L"common" / L"rocketleague" / L"TAGame" / L"CookedPCConsole";
		if (IsDir(c)) return c / L"mods";
	}
	for (auto& dir : EpicInstalls()) {
		fs::path c = dir / L"TAGame" / L"CookedPCConsole";
		if (Lower(dir.wstring()).find(L"rocketleague") != std::wstring::npos && IsDir(c)) return c / L"mods";
	}
	return {};
}

// ------------------------------------------------------------------ validation

struct Check { int level; std::wstring msg; };   // 0 ok, 1 warning, 2 error

static Check CheckModsFolder(const fs::path& p)
{
	if (p.empty()) return {2, L"Choose the folder where maps should go."};
	if (!p.is_absolute()) return {2, L"Enter a full path, such as D:\\SteamLibrary\\..."};
	fs::path parent = p.parent_path();
	bool exists = IsDir(p);
	if (Lower(parent.filename().wstring()) == L"cookedpcconsole" && IsDir(parent)) {
		if (Lower(p.filename().wstring()) != L"mods")
			return {1, L"Found Rocket League. The game reads maps from the \"mods\" folder."};
		return {0, exists ? L"Rocket League found." : L"Rocket League found. The mods folder will be created."};
	}
	if (!exists && !IsDir(parent)) return {2, L"This folder does not exist."};
	return {1, L"This is not inside Rocket League's TAGame\\CookedPCConsole folder."};
}

// ------------------------------------------------------------------ install

static bool WritePluginDll(const fs::path& dst, std::wstring& err)
{
	HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PLUGIN), RT_RCDATA);
	HGLOBAL h = r ? LoadResource(nullptr, r) : nullptr;
	const void* data = h ? LockResource(h) : nullptr;
	DWORD size = r ? SizeofResource(nullptr, r) : 0;
	if (!data || !size) { err = L"The plugin is missing from this setup program."; return false; }

	fs::path tmp = dst;
	tmp += L".new";
	HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	DWORD written = 0;
	bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, data, size, &written, nullptr) && written == size;
	if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
	if (ok && MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
	DeleteFileW(tmp.c_str());
	err = L"Could not write " + dst.wstring() + L".\nClose Rocket League and try again.";
	return false;
}

static bool EnablePlugin(const fs::path& cfg, std::wstring& err)
{
	std::string text = ReadAll(cfg);
	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line)) {
		std::wstring w = Lower(FromU8(line));
		if (w.rfind(L"plugin load dleverymaps", 0) == 0) return true;
	}
	std::ofstream out(cfg, std::ios::app | std::ios::binary);
	if (!text.empty() && text.back() != '\n') out << "\n";
	out << "plugin load dleverymaps\n";
	if (!out) { err = L"Could not update " + cfg.wstring() + L"."; return false; }
	return true;
}

static bool SaveInstallPath(const fs::path& file, const fs::path& mods, std::wstring& err)
{
	std::vector<std::string> lines;
	{
		std::ifstream in(file);
		std::string line;
		while (std::getline(in, line)) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line.rfind("install_path=", 0) != 0 && !line.empty()) lines.push_back(line);
		}
	}
	lines.insert(lines.begin(), "install_path=" + ToU8(mods.wstring()));
	std::ofstream out(file, std::ios::trunc | std::ios::binary);
	for (auto& l : lines) out << l << "\n";
	if (!out) { err = L"Could not save the settings to " + file.wstring() + L"."; return false; }
	return true;
}

static void Fail(const std::wstring& msg) { MessageBoxW(g_wnd, msg.c_str(), kTitle, MB_ICONERROR); }

static void Install()
{
	fs::path mods = Trimmed(EditText());
	Check c = CheckModsFolder(mods);
	if (c.level == 2) { Fail(c.msg); SetFocus(g_edit); return; }
	if (c.level == 1) {
		std::wstring q = c.msg + L"\n\nRocket League only loads maps from TAGame\\CookedPCConsole\\mods. Use this folder anyway?";
		if (MessageBoxW(g_wnd, q.c_str(), kTitle, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
	}
	while (RocketLeagueRunning()) {
		if (MessageBoxW(g_wnd, L"Rocket League is running. Close the game, then click Retry.", kTitle,
		                MB_ICONWARNING | MB_RETRYCANCEL) != IDRETRY) return;
	}

	SetCursor(LoadCursor(nullptr, IDC_WAIT));
	std::error_code ec;
	std::wstring err;
	fs::create_directories(mods, ec);
	if (ec) { Fail(L"Could not create " + mods.wstring() + L":\n" + FromU8(ec.message())); return; }
	fs::create_directories(g_bm / L"plugins", ec);
	fs::create_directories(g_bm / L"cfg", ec);
	fs::create_directories(g_bm / L"data" / L"DLeveryMaps", ec);
	if (!WritePluginDll(g_bm / L"plugins" / L"DLeveryMaps.dll", err) ||
	    !EnablePlugin(g_bm / L"cfg" / L"plugins.cfg", err) ||
	    !SaveInstallPath(g_bm / L"data" / L"DLeveryMaps" / L"settings.txt", mods, err)) {
		Fail(err);
		return;
	}

	g_installed = mods;
	g_done = true;
	ShowWindow(g_edit, SW_HIDE);
	ShowWindow(g_browse, SW_HIDE);
	ShowWindow(g_cancel, SW_HIDE);
	SetWindowTextW(g_ok, L"Close");
	SetFocus(g_ok);
	InvalidateRect(g_wnd, nullptr, TRUE);
}

static void Browse()
{
	IFileOpenDialog* dlg = nullptr;
	if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
	DWORD opts = 0;
	dlg->GetOptions(&opts);
	dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
	dlg->SetTitle(L"Select Rocket League's TAGame\\CookedPCConsole\\mods folder");
	fs::path start = Trimmed(EditText());
	while (!start.empty() && !IsDir(start) && start != start.root_path()) start = start.parent_path();
	IShellItem* item = nullptr;
	if (IsDir(start) && SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
		dlg->SetFolder(item);
		item->Release();
	}
	if (SUCCEEDED(dlg->Show(g_wnd)) && SUCCEEDED(dlg->GetResult(&item))) {
		PWSTR path = nullptr;
		if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
			SetWindowTextW(g_edit, ToModsFolder(path).c_str());
			CoTaskMemFree(path);
		}
		item->Release();
	}
	dlg->Release();
}

// ------------------------------------------------------------------ layout & painting

static const int kW = 580, kH = 404, kFooter = 72, kPad = 32;
static const int kBoxY = 236, kBoxH = 34;

static RECT BoxRect(const RECT& rc) { return {S(kPad), S(kBoxY), rc.right - S(kPad) - S(104), S(kBoxY + kBoxH)}; }

static void Layout()
{
	RECT rc;
	GetClientRect(g_wnd, &rc);
	RECT box = BoxRect(rc);
	TEXTMETRICW tm;
	HDC dc = GetDC(g_wnd);
	HGDIOBJ old = SelectObject(dc, g_fBody);
	GetTextMetricsW(dc, &tm);
	SelectObject(dc, old);
	ReleaseDC(g_wnd, dc);
	int eh = tm.tmHeight + S(2);
	MoveWindow(g_edit, box.left + S(10), (box.top + box.bottom - eh) / 2, box.right - box.left - S(20), eh, TRUE);
	MoveWindow(g_browse, rc.right - S(kPad) - S(96), box.top, S(96), box.bottom - box.top, TRUE);
	int by = rc.bottom - S(kFooter) + (S(kFooter) - S(32)) / 2;
	MoveWindow(g_ok, rc.right - S(kPad) - S(104), by, S(104), S(32), TRUE);
	MoveWindow(g_cancel, rc.right - S(kPad) - S(104) - S(8) - S(96), by, S(96), S(32), TRUE);
}

static void Text(HDC dc, HFONT f, COLORREF c, RECT r, const std::wstring& s, UINT flags = DT_LEFT | DT_TOP)
{
	SelectObject(dc, f);
	SetTextColor(dc, c);
	DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags | DT_NOPREFIX);
}

static void Fill(HDC dc, RECT r, COLORREF c)
{
	SetDCBrushColor(dc, c);
	FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

// A status line: an icon glyph then the message, both in the status colour.
static void Status(HDC dc, int x, int y, int w, int level, const std::wstring& msg)
{
	static const wchar_t* glyph[] = {L"\uE73E", L"\uE7BA", L"\uE783"};   // CheckMark, Warning, Error
	COLORREF c = level == 0 ? cGreen : level == 1 ? cOrange : cRed;
	Text(dc, g_fIcon, c, {x, y + S(3), x + S(20), y + S(22)}, glyph[level]);
	Text(dc, g_fBody, level == 0 ? cGray : c, {x + S(22), y, x + w, y + S(22)}, msg, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void Paint(HDC dc)
{
	RECT rc;
	GetClientRect(g_wnd, &rc);
	int w = rc.right, x = S(kPad), tw = w - 2 * S(kPad);
	SetBkMode(dc, TRANSPARENT);
	Fill(dc, rc, RGB(255, 255, 255));

	// Header
	DrawIconEx(dc, x, S(28), g_icon, S(48), S(48), 0, nullptr, DI_NORMAL);
	Text(dc, g_fTitle, cText, {x + S(64), S(26), w - x, S(56)}, L"DLeveryMaps");
	Text(dc, g_fBody, cGray, {x + S(64), S(56), w - x, S(80)},
	     g_update ? L"Update the map downloader for BakkesMod  \u00B7  By WeConnected" : L"Map downloader for BakkesMod  \u00B7  By WeConnected from www.aidellm.com");
	Fill(dc, {0, S(100), w, S(101)}, cLine);

	if (!g_done) {
		bool bmOk = IsDir(g_bm);
		Text(dc, g_fLabel, cText, {x, S(120), w - x, S(142)}, L"BakkesMod folder");
		Status(dc, x, S(146), tw, bmOk ? 0 : 2,
		       bmOk ? g_bm.wstring() : L"BakkesMod not found. Install BakkesMod and start it once first.");

		Text(dc, g_fLabel, cText, {x, S(186), w - x, S(208)}, L"Rocket League mods folder");
		Text(dc, g_fSmall, cGray, {x, S(209), w - x, S(229)},
		     L"Maps are installed here: ...\\rocketleague\\TAGame\\CookedPCConsole\\mods");

		RECT box = BoxRect(rc);
		SelectObject(dc, GetStockObject(DC_PEN));
		SelectObject(dc, GetStockObject(DC_BRUSH));
		SetDCPenColor(dc, g_editFocus ? cBlue : cBorder);
		SetDCBrushColor(dc, RGB(255, 255, 255));
		RoundRect(dc, box.left, box.top, box.right, box.bottom, S(8), S(8));
		if (g_editFocus) Fill(dc, {box.left + S(4), box.bottom - S(2), box.right - S(4), box.bottom - S(1)}, cBlue);

		Check c = CheckModsFolder(Trimmed(EditText()));
		Status(dc, x, S(kBoxY + kBoxH + 12), tw, c.level, c.msg);
	} else {
		Text(dc, g_fIconBig, cGreen, {0, S(122), w, S(176)}, L"\uEC61", DT_CENTER | DT_TOP | DT_SINGLELINE);
		Text(dc, g_fDone, cText, {0, S(184), w, S(212)},
		     g_update ? L"DLeveryMaps is updated" : L"DLeveryMaps is installed", DT_CENTER | DT_TOP | DT_SINGLELINE);
		Text(dc, g_fBody, cGray, {x, S(218), w - x, S(240)},
		     L"Start Rocket League, press F2 and open Plugins \u203A DLeveryMaps.", DT_CENTER | DT_TOP | DT_SINGLELINE);
		Text(dc, g_fSmall, cGray, {x, S(250), w - x, S(268)}, L"Maps go to", DT_CENTER | DT_TOP | DT_SINGLELINE);
		Text(dc, g_fSmall, cGray, {x, S(268), w - x, S(286)}, g_installed.wstring(),
		     DT_CENTER | DT_TOP | DT_SINGLELINE | DT_PATH_ELLIPSIS);
	}

	// Footer
	RECT foot = {0, rc.bottom - S(kFooter), w, rc.bottom};
	Fill(dc, foot, cFooter);
	Fill(dc, {0, foot.top, w, foot.top + 1}, cLine);
	Text(dc, g_fSmall, cGray, {x, foot.top, w - x, foot.bottom}, L"Version 1.1  \u00B7  DLeveryMaps.aidellm.com", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static HFONT MakeFont(const wchar_t* face, int pt, int weight = FW_NORMAL)
{
	return CreateFontW(-MulDiv(pt, g_dpi, 72), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
	                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
	switch (m) {
	case WM_CREATE: {
		g_wnd = h;
		auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id) {
			HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0, h,
			                         (HMENU)(INT_PTR)id, g_inst, nullptr);
			SendMessageW(c, WM_SETFONT, (WPARAM)g_fBody, FALSE);
			return c;
		};
		g_edit = mk(L"EDIT", L"", ES_AUTOHSCROLL, ID_EDIT);
		g_browse = mk(L"BUTTON", L"Browse...", BS_PUSHBUTTON, ID_BROWSE);
		g_cancel = mk(L"BUTTON", L"Cancel", BS_PUSHBUTTON, IDCANCEL);
		g_ok = mk(L"BUTTON", g_update ? L"Update" : L"Install", BS_DEFPUSHBUTTON, IDOK);
		SendMessageW(g_edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"D:\\SteamLibrary\\steamapps\\common\\rocketleague\\TAGame\\CookedPCConsole\\mods");
		SetWindowTextW(g_edit, DetectModsFolder().c_str());
		if (!IsDir(g_bm)) EnableWindow(g_ok, FALSE);
		Layout();
		return 0;
	}
	case WM_COMMAND:
		switch (LOWORD(wp)) {
		case IDOK:
			if (g_done) DestroyWindow(h);
			else Install();
			return 0;
		case IDCANCEL: DestroyWindow(h); return 0;
		case ID_BROWSE: Browse(); return 0;
		case ID_EDIT:
			if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) {
				g_editFocus = GetFocus() == g_edit;
				RECT rc;
				GetClientRect(h, &rc);
				rc.top = S(kBoxY - 4);
				rc.bottom = S(kBoxY + kBoxH + 40);
				InvalidateRect(h, &rc, FALSE);
			}
			return 0;
		}
		break;
	case WM_CTLCOLORBTN:   // Browse sits on white, the other buttons on the footer
		return (LRESULT)((HWND)lp == g_browse ? GetStockObject(WHITE_BRUSH) : g_footerBrush);
	case WM_ERASEBKGND: return 1;
	case WM_PRINTCLIENT: Paint((HDC)wp); return 0;
	case WM_PAINT: {
		PAINTSTRUCT ps;
		HDC dc = BeginPaint(h, &ps);
		RECT rc;
		GetClientRect(h, &rc);
		HDC mem = CreateCompatibleDC(dc);
		HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
		HGDIOBJ old = SelectObject(mem, bmp);
		Paint(mem);
		BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
		SelectObject(mem, old);
		DeleteObject(bmp);
		DeleteDC(mem);
		EndPaint(h, &ps);
		return 0;
	}
	case WM_DESTROY: PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(h, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show)
{
	g_inst = inst;
	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
	InitCommonControlsEx(&icc);
	g_dpi = GetDpiForSystem();

	PWSTR appdata = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata))) {
		g_bm = fs::path(appdata) / L"bakkesmod" / L"bakkesmod";
		CoTaskMemFree(appdata);
	}
	g_update = fs::exists(g_bm / L"plugins" / L"DLeveryMaps.dll");

	g_fBody = MakeFont(L"Segoe UI", 10);
	g_fSmall = MakeFont(L"Segoe UI", 9);
	g_fLabel = MakeFont(L"Segoe UI Semibold", 10, FW_SEMIBOLD);
	g_fTitle = MakeFont(L"Segoe UI Semibold", 17, FW_SEMIBOLD);
	g_fDone = MakeFont(L"Segoe UI Semibold", 14, FW_SEMIBOLD);
	g_fIcon = MakeFont(L"Segoe MDL2 Assets", 10);
	g_fIconBig = MakeFont(L"Segoe MDL2 Assets", 32);
	g_footerBrush = CreateSolidBrush(cFooter);
	g_icon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, S(48), S(48), 0);

	WNDCLASSEXW wc{sizeof(wc)};
	wc.lpfnWndProc = WndProc;
	wc.hInstance = inst;
	wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
	wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
	                               GetSystemMetrics(SM_CYSMICON), 0);
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc.lpszClassName = L"DLeveryMapsSetup";
	RegisterClassExW(&wc);

	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT r = {0, 0, S(kW), S(kH)};
	AdjustWindowRectEx(&r, style, FALSE, 0);
	int ww = r.right - r.left, wh = r.bottom - r.top;
	RECT work;
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	HWND h = CreateWindowExW(0, wc.lpszClassName, kTitle, style, work.left + (work.right - work.left - ww) / 2,
	                         work.top + (work.bottom - work.top - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr);
	ShowWindow(h, show);
	SetFocus(IsWindowEnabled(g_ok) ? g_ok : g_edit);

	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
		if (IsDialogMessageW(h, &msg)) continue;
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	CoUninitialize();
	return 0;
}
