#include "Core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <wincodec.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <chrono>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace dlm {

const char* StateName(MapState s)
{
	switch (s) {
	case MapState::Pending: return "Not installed";
	case MapState::NoDownload: return "No download on site";
	case MapState::Installed: return "Installed";
	case MapState::Update: return "Update available";
	case MapState::Queued: return "Queued";
	case MapState::Downloading: return "Downloading";
	case MapState::Extracting: return "Extracting";
	case MapState::Done: return "Installed (new)";
	case MapState::Failed: return "Failed";
	case MapState::Duplicate: return "Duplicate (skipped)";
	case MapState::Blacklisted: return "Blacklisted";
	}
	return "?";
}

// ---------------------------------------------------------------- strings

static std::wstring Widen(const std::string& s)
{
	if (s.empty()) return {};
	int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
	return w;
}

static std::string Narrow(const std::wstring& w)
{
	if (w.empty()) return {};
	int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
	return s;
}

fs::path U8Path(const std::string& s) { return fs::path(Widen(s)); }
std::string PathToU8(const fs::path& p) { return Narrow(p.wstring()); }

static std::string Lower(std::string s)
{
	for (auto& c : s) c = (char)std::tolower((unsigned char)c);
	return s;
}

static std::string Trim(const std::string& s)
{
	size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return {};
	size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

static void AppendUtf8(std::string& out, unsigned long cp)
{
	if (cp < 0x80) out += (char)cp;
	else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
	else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
	else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
}

std::string HtmlDecode(const std::string& s)
{
	std::string out;
	out.reserve(s.size());
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] != '&') { out += s[i]; continue; }
		size_t semi = s.find(';', i);
		if (semi == std::string::npos || semi - i > 10) { out += s[i]; continue; }
		std::string ent = s.substr(i + 1, semi - i - 1);
		if (ent == "amp") out += '&';
		else if (ent == "lt") out += '<';
		else if (ent == "gt") out += '>';
		else if (ent == "quot") out += '"';
		else if (ent == "apos") out += '\'';
		else if (ent == "nbsp") out += ' ';
		else if (!ent.empty() && ent[0] == '#') {
			unsigned long cp = 0;
			try {
				cp = (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) ? std::stoul(ent.substr(2), nullptr, 16)
				                                                          : std::stoul(ent.substr(1));
			} catch (...) { out += s.substr(i, semi - i + 1); i = semi; continue; }
			AppendUtf8(out, cp);
		} else { out += s.substr(i, semi - i + 1); }
		i = semi;
	}
	return out;
}

std::string SanitizeFolderName(const std::string& in)
{
	std::string s;
	for (unsigned char c : in) {
		if (c < 0x20 || std::strchr("<>:\"/\\|?*", c)) s += ' ';
		else s += (char)c;
	}
	// collapse spaces
	std::string t;
	for (char c : s) {
		if (c == ' ' && !t.empty() && t.back() == ' ') continue;
		t += c;
	}
	if (t.size() > 80) {
		size_t cut = 80;
		while (cut > 0 && ((unsigned char)t[cut] & 0xC0) == 0x80) --cut; // keep UTF-8 whole
		t.resize(cut);
	}
	t = Trim(t);
	while (!t.empty() && (t.back() == '.' || t.back() == ' ')) t.pop_back();
	static const char* reserved[] = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "lpt1", "lpt2", "lpt3"};
	for (auto r : reserved)
		if (Lower(t) == r) t = "_" + t;
	return t;
}

// ---------------------------------------------------------------- HTTP

namespace {
struct Handle {
	HINTERNET h = nullptr;
	~Handle() { if (h) WinHttpCloseHandle(h); }
};

std::string WinErr(const char* what)
{
	return std::string(what) + " failed (error " + std::to_string(GetLastError()) + ")";
}

// Opens a GET request and reads the status. Body still to be read by the caller.
bool OpenGet(const std::string& url, HttpResult& r, Handle& ses, Handle& con, Handle& req)
{
	std::wstring w = Widen(url);
	URL_COMPONENTS uc{};
	uc.dwStructSize = sizeof(uc);
	uc.dwSchemeLength = (DWORD)-1;
	uc.dwHostNameLength = (DWORD)-1;
	uc.dwUrlPathLength = (DWORD)-1;
	uc.dwExtraInfoLength = (DWORD)-1;
	if (!WinHttpCrackUrl(w.c_str(), 0, 0, &uc)) { r.error = "Bad URL: " + url; return false; }
	std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
	std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength + uc.dwExtraInfoLength);
	if (path.empty()) path = L"/";

	ses.h = WinHttpOpen(L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) DLeveryMaps/1.0",
	                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!ses.h) { r.error = WinErr("WinHttpOpen"); return false; }
	WinHttpSetTimeouts(ses.h, 15000, 15000, 30000, 60000);
	DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
	protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
	WinHttpSetOption(ses.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

	con.h = WinHttpConnect(ses.h, host.c_str(), uc.nPort, 0);
	if (!con.h) { r.error = WinErr("WinHttpConnect"); return false; }
	req.h = WinHttpOpenRequest(con.h, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
	                           uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
	if (!req.h) { r.error = WinErr("WinHttpOpenRequest"); return false; }
	if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
		r.error = WinErr("Sending the request");
		return false;
	}
	if (!WinHttpReceiveResponse(req.h, nullptr)) { r.error = WinErr("Receiving the response"); return false; }
	DWORD code = 0, size = sizeof(code);
	WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
	                    &code, &size, WINHTTP_NO_HEADER_INDEX);
	r.status = (int)code;
	if (code != 200) { r.error = "HTTP " + std::to_string(code); return false; }
	return true;
}

uint64_t ContentLength(HINTERNET req)
{
	wchar_t buf[64];
	DWORD size = sizeof(buf);
	if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, buf, &size,
	                         WINHTTP_NO_HEADER_INDEX))
		return 0;
	try { return std::stoull(buf); } catch (...) { return 0; }
}

// Reads the body in chunks; sink returns false to abort.
bool ReadBody(HINTERNET req, HttpResult& r, const std::atomic<bool>* cancel,
              const std::function<bool(const char*, DWORD)>& sink)
{
	std::vector<char> buf(256 * 1024);
	for (;;) {
		if (cancel && *cancel) { r.cancelled = true; r.error = "Cancelled"; return false; }
		DWORD got = 0;
		if (!WinHttpReadData(req, buf.data(), (DWORD)buf.size(), &got)) { r.error = WinErr("Reading data"); return false; }
		if (got == 0) return true;
		if (!sink(buf.data(), got)) return false;
	}
}
} // namespace

std::string HttpGetString(const std::string& url, HttpResult& r, const std::atomic<bool>* cancel)
{
	Handle ses, con, req;
	if (!OpenGet(url, r, ses, con, req)) return {};
	std::string body;
	if (!ReadBody(req.h, r, cancel, [&](const char* d, DWORD n) { body.append(d, n); return true; })) return {};
	return body;
}

bool HttpDownloadFile(const std::string& url, const fs::path& dest, HttpResult& r, const std::atomic<bool>* cancel,
                      const ProgressFn& progress)
{
	Handle ses, con, req;
	if (!OpenGet(url, r, ses, con, req)) return false;
	uint64_t total = ContentLength(req.h), done = 0;
	fs::path part = dest;
	part += L".part";
	std::error_code ec;
	fs::create_directories(dest.parent_path(), ec);
	bool ok;
	{
		std::ofstream out(part, std::ios::binary | std::ios::trunc);
		if (!out) { r.error = "Cannot write " + PathToU8(part); return false; }
		ok = ReadBody(req.h, r, cancel, [&](const char* d, DWORD n) {
			out.write(d, n);
			if (!out) { r.error = "Disk write failed (disk full?)"; return false; }
			done += n;
			if (progress) progress(done, total);
			return true;
		});
	}
	if (ok && total && done != total) { r.error = "Download incomplete"; ok = false; }
	if (!ok) { fs::remove(part, ec); return false; }
	fs::remove(dest, ec);
	fs::rename(part, dest, ec);
	if (ec) { r.error = "Rename failed: " + ec.message(); return false; }
	return true;
}

// ---------------------------------------------------------------- parsing

std::vector<int> ParseMapIds(const std::string& html)
{
	std::vector<int> ids;
	std::set<int> seen;
	const std::string key = "href=\"/maps/";
	for (size_t p = html.find(key); p != std::string::npos; p = html.find(key, p + 1)) {
		size_t a = p + key.size(), b = a;
		while (b < html.size() && std::isdigit((unsigned char)html[b])) ++b;
		if (b == a || b >= html.size() || html[b] != '"') continue;
		int id = std::atoi(html.substr(a, b - a).c_str());
		if (seen.insert(id).second) ids.push_back(id);
	}
	return ids;
}

static std::string Between(const std::string& s, size_t from, const std::string& open, const std::string& close,
                           size_t limit = std::string::npos)
{
	size_t a = s.find(open, from);
	if (a == std::string::npos || a >= limit) return {};
	a += open.size();
	size_t b = s.find(close, a);
	if (b == std::string::npos || b > limit) return {};
	return s.substr(a, b - a);
}

std::vector<MapEntry> ParseListCards(const std::string& html)
{
	std::vector<MapEntry> cards;
	const std::string key = "<a href=\"/maps/";
	for (size_t p = html.find(key); p != std::string::npos;) {
		size_t a = p + key.size(), b = a;
		while (b < html.size() && std::isdigit((unsigned char)html[b])) ++b;
		size_t next = html.find(key, b);
		if (b > a && b < html.size() && html[b] == '"') {
			MapEntry m;
			m.id = std::atoi(html.substr(a, b - a).c_str());
			std::string img = Between(html, b, "src=\"https://cdn.bakkesplugins.com/uploads/", "\"", next);
			if (!img.empty()) m.image = "https://cdn.bakkesplugins.com/uploads/" + HtmlDecode(img);
			size_t h2 = html.find("<h2", b);
			if (h2 != std::string::npos && h2 < next) m.title = Trim(HtmlDecode(Between(html, h2, ">", "</h2>", next)));
			size_t au = html.find("<span class=\"truncate", b);
			if (au != std::string::npos && au < next) m.author = Trim(HtmlDecode(Between(html, au, "title=\"", "\"", next)));
			cards.push_back(m);
		}
		p = next;
	}
	return cards;
}

int ParsePageCount(const std::string& html)
{
	std::string s = html;
	for (size_t p; (p = s.find("<!-- -->")) != std::string::npos;) s.erase(p, 8);
	size_t p = s.find("Page 1 of ");
	if (p == std::string::npos) return 0;
	return std::atoi(s.c_str() + p + 10);
}

bool ParseMapPage(const std::string& html, MapEntry& out)
{
	size_t t = html.find("<title>");
	if (t != std::string::npos) {
		size_t e = html.find("</title>", t);
		std::string title = HtmlDecode(html.substr(t + 7, e == std::string::npos ? 0 : e - t - 7));
		const std::string suffix = " - BakkesPlugins";
		if (title.size() > suffix.size() && title.compare(title.size() - suffix.size(), suffix.size(), suffix) == 0)
			title.resize(title.size() - suffix.size());
		out.title = Trim(title);
	}
	if (out.title.empty()) out.title = "Map " + std::to_string(out.id);
	std::string img = HtmlDecode(Between(html, 0, "property=\"og:image\" content=\"", "\""));
	if (img.rfind("https://", 0) == 0) out.image = img;
	out.author = Trim(HtmlDecode(Between(html, 0, "property=\"article:author\" content=\"", "\"")));

	// Download button: first CDN upload link that is an archive (not a preview image).
	out.url.clear();
	const std::string key = "href=\"https://cdn.bakkesplugins.com/uploads/";
	for (size_t p = html.find(key); p != std::string::npos; p = html.find(key, p + 1)) {
		size_t a = p + 6, e = html.find('"', a);
		if (e == std::string::npos) break;
		std::string url = HtmlDecode(html.substr(a, e - a));
		std::string low = Lower(url);
		auto ends = [&](const char* ext) {
			size_t n = std::strlen(ext);
			return low.size() > n && low.compare(low.size() - n, n, ext) == 0;
		};
		if (ends(".zip") || ends(".rar") || ends(".7z")) { out.url = url; break; }
	}
	return !out.title.empty();
}

// ---------------------------------------------------------------- files

fs::path DetectModsFolder(const fs::path& bakkesmodPath)
{
	std::error_code ec;
	// 1. Workshop Map Loader's own setting (bakkesmod/data/WorkshopMapLoader/workshopmaploader.cfg)
	std::ifstream cfg(bakkesmodPath / L"data" / L"WorkshopMapLoader" / L"workshopmaploader.cfg");
	std::string line;
	while (cfg && std::getline(cfg, line)) {
		if (line.rfind("MapsFolderPath", 0) != 0) continue;
		size_t a = line.find('"'), b = line.rfind('"');
		if (a != std::string::npos && b > a) {
			fs::path p = U8Path(line.substr(a + 1, b - a - 1));
			if (!p.empty() && fs::is_directory(p, ec)) return p;
		}
	}
	// 2. The running game: <rl>\Binaries\Win64\RocketLeague.exe -> <rl>\TAGame\CookedPCConsole\mods
	wchar_t exe[MAX_PATH * 2];
	DWORD n = GetModuleFileNameW(nullptr, exe, (DWORD)std::size(exe));
	if (n) {
		fs::path p = fs::path(exe).parent_path().parent_path().parent_path() / L"TAGame" / L"CookedPCConsole";
		if (fs::is_directory(p, ec)) return p / L"mods";
	}
	return {};
}

bool ExtractZip(const fs::path& zip, const fs::path& destDir, std::string& err)
{
	std::error_code ec;
	fs::create_directories(destDir, ec);
	wchar_t sys[MAX_PATH];
	GetSystemDirectoryW(sys, MAX_PATH);
	fs::path tar = fs::path(sys) / L"tar.exe";
	std::wstring cmd;
	if (fs::exists(tar, ec)) {
		cmd = L"\"" + tar.wstring() + L"\" -xf \"" + zip.wstring() + L"\" -C \"" + destDir.wstring() + L"\"";
	} else {
		auto q = [](std::wstring s) {
			for (size_t p = 0; (p = s.find(L'\'', p)) != std::wstring::npos; p += 2) s.insert(p, 1, L'\'');
			return L"'" + s + L"'";
		};
		cmd = L"powershell.exe -NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath " + q(zip.wstring()) +
		      L" -DestinationPath " + q(destDir.wstring()) + L" -Force\"";
	}

	fs::path logPath = zip;
	logPath += L".log";
	SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
	HANDLE logFile = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
	                             FILE_ATTRIBUTE_NORMAL, nullptr);
	STARTUPINFOW si{};
	si.cb = sizeof(si);
	if (logFile != INVALID_HANDLE_VALUE) {
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdOutput = logFile;
		si.hStdError = logFile;
		si.hStdInput = nullptr;
	}
	PROCESS_INFORMATION pi{};
	std::vector<wchar_t> buf(cmd.begin(), cmd.end());
	buf.push_back(0);
	BOOL started = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
	                              &si, &pi);
	if (logFile != INVALID_HANDLE_VALUE) CloseHandle(logFile);
	if (!started) {
		err = "Could not start the unzip tool (error " + std::to_string(GetLastError()) + ")";
		fs::remove(logPath, ec);
		return false;
	}
	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD code = 1;
	GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);
	if (code != 0) {
		std::ifstream lf(logPath);
		std::stringstream ss;
		ss << lf.rdbuf();
		std::string msg = Trim(ss.str());
		if (msg.size() > 300) msg = msg.substr(msg.size() - 300);
		err = "Unzip failed (exit " + std::to_string(code) + ")" + (msg.empty() ? "" : ": " + msg);
	}
	fs::remove(logPath, ec);
	return code == 0;
}

namespace {
template <class T> struct Com {
	T* p = nullptr;
	~Com() { if (p) p->Release(); }
	T** operator&() { return &p; }
	T* operator->() { return p; }
};
} // namespace

bool ConvertToPng(const fs::path& in, const fs::path& out, unsigned maxWidth, std::string& err)
{
	auto bad = [&](const char* what, HRESULT hr) {
		char buf[32];
		snprintf(buf, sizeof(buf), " (0x%08lX)", (unsigned long)hr);
		err = std::string(what) + buf;
		return false;
	};
	Com<IWICImagingFactory> f;
	HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
	if (FAILED(hr)) return bad("WIC unavailable", hr);
	Com<IWICBitmapDecoder> dec;
	if (FAILED(hr = f->CreateDecoderFromFilename(in.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)))
		return bad("Unknown picture format", hr);
	Com<IWICBitmapFrameDecode> frame;
	if (FAILED(hr = dec->GetFrame(0, &frame))) return bad("Cannot read the picture", hr);
	UINT w = 0, h = 0;
	frame->GetSize(&w, &h);
	if (!w || !h) return bad("Empty picture", E_FAIL);
	IWICBitmapSource* src = frame.p;
	Com<IWICBitmapScaler> scaler;
	UINT ow = w, oh = h;
	if (maxWidth && w > maxWidth) {
		ow = maxWidth;
		oh = std::max<UINT>(1, (UINT)((uint64_t)h * maxWidth / w));
		if (FAILED(hr = f->CreateBitmapScaler(&scaler)) ||
		    FAILED(hr = scaler->Initialize(frame.p, ow, oh, WICBitmapInterpolationModeFant)))
			return bad("Cannot scale the picture", hr);
		src = scaler.p;
	}
	Com<IWICFormatConverter> conv;
	if (FAILED(hr = f->CreateFormatConverter(&conv)) ||
	    FAILED(hr = conv->Initialize(src, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
	                                 WICBitmapPaletteTypeCustom)))
		return bad("Cannot convert the picture", hr);

	fs::path tmp = out;
	tmp += L".tmp";
	std::error_code ec;
	{
		Com<IWICStream> st;
		Com<IWICBitmapEncoder> enc;
		Com<IWICBitmapFrameEncode> fe;
		Com<IPropertyBag2> props;
		WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
		if (FAILED(hr = f->CreateStream(&st)) || FAILED(hr = st->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE)) ||
		    FAILED(hr = f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) ||
		    FAILED(hr = enc->Initialize(st.p, WICBitmapEncoderNoCache)) || FAILED(hr = enc->CreateNewFrame(&fe, &props)) ||
		    FAILED(hr = fe->Initialize(props.p)) || FAILED(hr = fe->SetSize(ow, oh)) ||
		    FAILED(hr = fe->SetPixelFormat(&fmt)) || FAILED(hr = fe->WriteSource(conv.p, nullptr)) ||
		    FAILED(hr = fe->Commit()) || FAILED(hr = enc->Commit())) {
			bad("Cannot write the PNG", hr);
			hr = E_FAIL;
		}
	}
	if (FAILED(hr)) { fs::remove(tmp, ec); return false; }
	fs::remove(out, ec);
	fs::rename(tmp, out, ec);
	if (ec) { err = "Rename failed: " + ec.message(); return false; }
	return true;
}

static std::string UrlEncode(const std::string& s)
{
	std::string out;
	char buf[4];
	for (unsigned char c : s) {
		if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
		else { snprintf(buf, sizeof(buf), "%%%02X", c); out += buf; }
	}
	return out;
}

ThumbCache::~ThumbCache()
{
	{
		std::lock_guard<std::mutex> lk(mtx_);
		stop_ = true;
	}
	cancel_ = true;
	cv_.notify_all();
	for (auto& t : threads_)
		if (t.joinable()) t.join();
}

void ThumbCache::SetFolder(const fs::path& p)
{
	std::lock_guard<std::mutex> lk(mtx_);
	folder_ = p;
	info_.clear();
	std::ifstream in(p / L"info.tsv");
	std::string line;
	while (in && std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		std::vector<std::string> f;
		std::istringstream ls(line);
		for (std::string x; std::getline(ls, x, '\t');) f.push_back(x);
		if (f.size() >= 3 && std::atoi(f[0].c_str()) > 0) info_[std::atoi(f[0].c_str())] = {f[1], f[2]};
	}
}

void ThumbCache::SaveInfo(int id, const PageInfo& pi)
{
	info_[id] = pi;
	std::error_code ec;
	fs::create_directories(folder_, ec);
	auto clean = [](std::string s) {
		for (auto& c : s)
			if (c == '\t' || c == '\n' || c == '\r') c = ' ';
		return s;
	};
	std::ofstream out(folder_ / L"info.tsv", std::ios::app | std::ios::binary);
	out << id << '\t' << clean(pi.title) << '\t' << clean(pi.author) << '\n';
}

void ThumbCache::StartThreads()
{
	if (threads_.empty())
		for (int k = 0; k < 2; ++k) threads_.emplace_back([this] { Worker(); });
	cv_.notify_one();
}

bool ThumbCache::Info(int id, PageInfo& out, bool ask)
{
	std::lock_guard<std::mutex> lk(mtx_);
	auto it = info_.find(id);
	if (it != info_.end()) {
		out = it->second;
		return true;
	}
	if (!ask || id <= 0 || folder_.empty() || stop_ || !infoAsked_.insert(id).second) return false;
	ThumbSource src;
	src.pageId = id;
	src.infoOnly = true;
	queue_.emplace_back("", src);
	StartThreads();
	return false;
}

fs::path ThumbCache::Get(const std::string& key, const ThumbSource& src)
{
	std::lock_guard<std::mutex> lk(mtx_);
	if (folder_.empty() || stop_ || key.empty()) return {};
	fs::path png = folder_ / (Widen(key) + L".png");
	auto it = state_.find(key);
	if (it != state_.end()) return it->second == St::Ready ? png : fs::path();
	std::error_code ec;
	if (fs::exists(png, ec)) { state_[key] = St::Ready; return png; }
	if (src.imageUrl.empty() && src.pageId <= 0 && src.localFile.empty()) return {};
	state_[key] = St::Queued;
	queue_.emplace_back(key, src);
	StartThreads();
	return {};
}

void ThumbCache::Worker()
{
	HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	for (;;) {
		std::pair<std::string, ThumbSource> job;
		fs::path folder;
		{
			std::unique_lock<std::mutex> lk(mtx_);
			cv_.wait(lk, [&] { return stop_ || !queue_.empty(); });
			if (stop_) break;
			job = queue_.back(); // newest request first: the rows on screen now
			queue_.pop_back();
			folder = folder_;
		}
		std::error_code ec;
		fs::create_directories(folder, ec);
		fs::path dl = folder / (Widen(job.first) + L".download");
		fs::path png = folder / (Widen(job.first) + L".png");
		const ThumbSource& src = job.second;
		bool ok = false;
		std::string err;
		if (src.infoOnly) {
			HttpResult r;
			MapEntry m;
			m.id = src.pageId;
			std::string html = HttpGetString(std::string(kSiteRoot) + "/maps/" + std::to_string(src.pageId), r, &cancel_);
			if (r.error.empty() && ParseMapPage(html, m)) {
				std::lock_guard<std::mutex> lk(mtx_);
				SaveInfo(src.pageId, {m.title, m.author});
			}
			continue;
		}
		if (!src.localFile.empty()) {
			ok = ConvertToPng(U8Path(src.localFile), png, 256, err);
		} else {
			std::string image = src.imageUrl;
			if (image.empty() && src.pageId > 0) { // read the picture's address from the map's page
				HttpResult r;
				MapEntry m;
				m.id = src.pageId;
				std::string html = HttpGetString(std::string(kSiteRoot) + "/maps/" + std::to_string(src.pageId), r, &cancel_);
				if (r.error.empty()) {
					ParseMapPage(html, m);
					image = m.image;
					std::lock_guard<std::mutex> lk(mtx_);
					SaveInfo(src.pageId, {m.title, m.author});
				}
			}
			// The site resizes pictures for its own pages: 256 px wide is a few KB instead of a full screenshot.
			std::vector<std::string> urls;
			if (!image.empty()) {
				urls.push_back(std::string(kSiteRoot) + "/_next/image?url=" + UrlEncode(image) + "&w=256&q=75");
				urls.push_back(image);
			}
			for (auto& u : urls) {
				HttpResult r;
				if (HttpDownloadFile(u, dl, r, &cancel_, nullptr) && ConvertToPng(dl, png, 256, err)) { ok = true; break; }
				if (cancel_) break;
			}
			fs::remove(dl, ec);
		}
		std::lock_guard<std::mutex> lk(mtx_);
		state_[job.first] = ok ? St::Ready : St::Failed;
	}
	if (SUCCEEDED(co)) CoUninitialize();
}

static bool HasAnyFile(const fs::path& dir)
{
	std::error_code ec;
	if (!fs::is_directory(dir, ec)) return false;
	for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
	     it.increment(ec))
		if (it->is_regular_file(ec)) return true;
	return false;
}

static bool HasMapFile(const fs::path& dir)
{
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
	     it.increment(ec)) {
		std::wstring ext = it->path().extension().wstring();
		for (auto& c : ext) c = (wchar_t)towlower(c);
		if (ext == L".udk" || ext == L".upk") return true;
	}
	return false;
}

// Bytes in a folder, or nothing when it holds no file.
static std::optional<uint64_t> FolderSize(const fs::path& dir)
{
	std::error_code ec;
	if (!fs::is_directory(dir, ec)) return std::nullopt;
	bool any = false;
	uint64_t bytes = 0;
	for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
	     it.increment(ec))
		if (it->is_regular_file(ec)) {
			any = true;
			bytes += it->file_size(ec);
		}
	if (!any) return std::nullopt;
	return bytes;
}

// ---------------------------------------------------------------- manager

static const wchar_t* kManifest = L".dleverymaps.tsv";
static const wchar_t* kTempDir = L".dleverymaps_tmp";
static const wchar_t* kBlacklist = L"blacklist.txt"; // in the data folder
static const wchar_t* kCatalog = L"maps.tsv";        // the last scan, in the data folder
// Manifest folder value for a map skipped because its package name is taken: "=DUP:<folder it duplicates>".
static const std::string kDupPrefix = "=DUP:";
static bool IsDupRow(const std::string& folder) { return folder.rfind(kDupPrefix, 0) == 0; }

static bool IsPackage(const fs::path& p)
{
	std::wstring ext = p.extension().wstring();
	for (auto& c : ext) c = (wchar_t)towlower(c);
	return ext == L".upk" || ext == L".udk" || ext == L".u";
}

static std::wstring LowerW(std::wstring s)
{
	for (auto& c : s) c = (wchar_t)towlower(c);
	return s;
}

Manager::~Manager() { Stop(); }

void Manager::SetModsFolder(const fs::path& p)
{
	{
		std::lock_guard<std::mutex> lk(mtx_);
		if (p == mods_) return;
		mods_ = p;
	}
	bool hasMaps;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		hasMaps = !maps_.empty();
	}
	if (!busy_ && hasMaps) {
		LoadManifest();
		RefreshStates();
	}
}

fs::path Manager::GetModsFolder()
{
	std::lock_guard<std::mutex> lk(mtx_);
	return mods_;
}

void Manager::StartScan() { Start(Job::Scan); }
void Manager::StartDownloadAll() { Start(Job::Download); }
void Manager::StartFixDuplicates() { Start(Job::FixDuplicates); }
void Manager::StartDeleteDuplicates() { Start(Job::DeleteDuplicates); }

void Manager::StartDeleteMaps(const std::vector<int>& ids, bool blacklist)
{
	std::vector<DeleteItem> items;
	for (int id : ids) items.push_back({id, "", ""});
	StartDelete(items, blacklist);
}

void Manager::StartDelete(const std::vector<DeleteItem>& items, bool blacklist)
{
	if (busy_ || items.empty()) return;
	jobItems_ = items;
	jobFlag_ = blacklist;
	Start(Job::DeleteMaps);
}

void Manager::StartLocalScan() { Start(Job::Local); }

void Manager::StartBlacklist(const std::vector<int>& ids, bool on)
{
	if (busy_ || ids.empty()) return;
	jobIds_ = ids;
	jobFlag_ = on;
	Start(Job::Blacklist);
}

fs::path Manager::BlacklistFile()
{
	std::lock_guard<std::mutex> lk(mtx_);
	return data_.empty() ? fs::path() : data_ / kBlacklist;
}

void Manager::SetDataFolder(const fs::path& p)
{
	{
		std::lock_guard<std::mutex> lk(mtx_);
		data_ = p;
	}
	LoadBlacklist(); // the saved map list is read by the next job, off the game thread
}

void Manager::LoadBlacklist()
{
	fs::path file = BlacklistFile();
	std::map<int, std::string> rows;
	std::ifstream in(file);
	std::string line;
	while (in && std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty() || line[0] == '#') continue;
		int id = std::atoi(line.c_str());
		if (id <= 0) continue;
		size_t tab = line.find('\t');
		rows[id] = tab == std::string::npos ? std::string() : line.substr(tab + 1);
	}
	std::lock_guard<std::mutex> lk(mtx_);
	blacklist_ = std::move(rows);
}

void Manager::SaveBlacklist()
{
	std::map<int, std::string> rows;
	fs::path dir;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		rows = blacklist_;
		dir = data_;
	}
	if (dir.empty()) return;
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::ofstream out(dir / kBlacklist, std::ios::trunc | std::ios::binary);
	out << "# DLeveryMaps blacklist: these maps are never downloaded. One map per line: id<TAB>title\n";
	for (auto& [id, title] : rows) out << id << '\t' << title << '\n';
}

static std::string NoTabs(std::string s)
{
	for (auto& c : s)
		if (c == '\t' || c == '\n' || c == '\r') c = ' ';
	return s;
}

void Manager::SaveCatalog()
{
	std::vector<MapEntry> maps;
	fs::path dir;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		maps = maps_;
		dir = data_;
	}
	if (dir.empty() || maps.empty()) return;
	std::error_code ec;
	fs::create_directories(dir, ec);
	fs::path tmp = dir / L"maps.tsv.tmp";
	{
		std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
		for (auto& m : maps)
			out << m.id << '\t' << NoTabs(m.title) << '\t' << m.url << '\t' << NoTabs(m.folder) << '\t' << m.image << '\t'
			    << NoTabs(m.author) << '\n';
		if (!out) return;
	}
	fs::remove(dir / kCatalog, ec);
	fs::rename(tmp, dir / kCatalog, ec);
}

void Manager::LoadCatalog()
{
	fs::path dir;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		if (!maps_.empty() || data_.empty()) return;
		dir = data_;
	}
	std::ifstream in(dir / kCatalog);
	std::vector<MapEntry> maps;
	std::string line;
	while (in && std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		std::vector<std::string> f;
		std::istringstream ls(line);
		for (std::string x; std::getline(ls, x, '\t');) f.push_back(x);
		if (f.size() < 4) continue;
		MapEntry m;
		m.id = std::atoi(f[0].c_str());
		m.title = f[1];
		m.url = f[2];
		m.folder = f[3];
		if (f.size() > 4) m.image = f[4];
		if (f.size() > 5) m.author = f[5];
		if (m.id > 0 && !m.folder.empty()) maps.push_back(std::move(m));
	}
	if (maps.empty()) return;
	LoadManifest();
	size_t count = maps.size();
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& m : maps) {
			auto it = manifest_.find(m.id);
			if (it != manifest_.end() && !IsDupRow(it->second.folder)) m.folder = it->second.folder;
		}
		if (!maps_.empty()) return;
		maps_ = std::move(maps);
	}
	RefreshStates();
	Log(false, "Map list from the last scan loaded (" + std::to_string(count) + " maps). \"Scan site\" refreshes it.");
}

void Manager::Start(Job job)
{
	if (busy_.exchange(true)) return;
	if (thread_.joinable()) thread_.join();
	cancel_ = false;
	thread_ = std::thread([this, job] { Run(job); });
}

void Manager::Stop()
{
	cancel_ = true;
	if (thread_.joinable()) thread_.join();
}

Snapshot Manager::GetSnapshot()
{
	std::lock_guard<std::mutex> lk(mtx_);
	Snapshot s;
	s.maps = maps_;
	s.log = log_;
	s.status = status_;
	s.busy = busy_;
	s.scanned = scanned_ || !maps_.empty();
	s.fromCache = !scanned_ && !maps_.empty();
	s.sessionBytes = sessionBytes_;
	s.blacklisted = blacklist_.size();
	s.local = local_;
	s.localScanned = localScanned_;
	return s;
}

void Manager::ClearLog()
{
	std::lock_guard<std::mutex> lk(mtx_);
	log_.clear();
}

void Manager::Log(bool error, const std::string& text)
{
	std::lock_guard<std::mutex> lk(mtx_);
	log_.push_back({error, text});
	if (log_.size() > 1000) log_.erase(log_.begin(), log_.begin() + 200);
}

void Manager::SetStatus(const std::string& s)
{
	std::lock_guard<std::mutex> lk(mtx_);
	status_ = s;
}

void Manager::SetMap(size_t i, const std::function<void(MapEntry&)>& fn)
{
	std::lock_guard<std::mutex> lk(mtx_);
	if (i < maps_.size()) fn(maps_[i]);
}

MapEntry Manager::GetMap(size_t i)
{
	std::lock_guard<std::mutex> lk(mtx_);
	return i < maps_.size() ? maps_[i] : MapEntry{};
}

void Manager::LoadManifest()
{
	fs::path mods = GetModsFolder();
	std::map<int, ManifestRow> rows;
	std::error_code ec;
	// Maps installed by the older BakkesAllMaps plugin count as installed.
	if (!fs::exists(mods / kManifest, ec) && fs::exists(mods / L".bakkesallmaps.tsv", ec))
		fs::copy_file(mods / L".bakkesallmaps.tsv", mods / kManifest, ec);
	std::ifstream in(mods / kManifest);
	std::string line;
	while (in && std::getline(in, line)) {
		std::istringstream ls(line);
		std::string id, url, folder;
		if (std::getline(ls, id, '\t') && std::getline(ls, url, '\t') && std::getline(ls, folder)) {
			if (!folder.empty() && folder.back() == '\r') folder.pop_back();
			rows[std::atoi(id.c_str())] = {url, folder};
		}
	}
	std::lock_guard<std::mutex> lk(mtx_);
	manifest_ = std::move(rows);
}

void Manager::AppendManifest(int id, const std::string& url, const std::string& folder)
{
	// Later rows win when the manifest is read back, so appending is enough to change a row.
	std::lock_guard<std::mutex> lk(mtx_);
	manifest_[id] = {url, folder};
	std::ofstream out(mods_ / kManifest, std::ios::app | std::ios::binary);
	out << id << '\t' << url << '\t' << folder << '\n';
}

void Manager::RefreshStates()
{
	std::vector<MapEntry> maps;
	std::map<int, ManifestRow> manifest;
	std::map<int, std::string> blacklist;
	fs::path mods;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		maps = maps_;
		manifest = manifest_;
		blacklist = blacklist_;
		mods = mods_;
	}
	for (auto& m : maps) {
		m.error.clear();
		m.bytesDone = m.bytesTotal = 0;
		std::optional<uint64_t> size;
		if (!mods.empty() && !m.folder.empty()) size = FolderSize(mods / U8Path(m.folder));
		m.diskBytes = size.value_or(0);
		if (blacklist.count(m.id)) {
			m.state = MapState::Blacklisted;
			if (size) m.error = "still in the mods folder";
			continue;
		}
		if (m.url.empty()) { m.state = MapState::NoDownload; continue; }
		auto dup = manifest.find(m.id);
		if (dup != manifest.end() && IsDupRow(dup->second.folder) && dup->second.url == m.url) {
			m.state = MapState::Duplicate;
			m.error = "same file as \"" + dup->second.folder.substr(kDupPrefix.size()) + "\"";
			continue;
		}
		bool installed = size.has_value();
		auto it = manifest.find(m.id);
		if (!installed) m.state = MapState::Pending;
		else if (it != manifest.end() && it->second.url != m.url) m.state = MapState::Update;
		else m.state = MapState::Installed;
	}
	std::lock_guard<std::mutex> lk(mtx_);
	maps_ = std::move(maps);
}

void Manager::Run(Job job)
{
	auto t0 = std::chrono::steady_clock::now();
	const bool download = job == Job::Download;
	bool ok = true;
	int moved = 0;
	try {
		if (job != Job::Scan) LoadCatalog(); // does nothing once there is a list
		if (job == Job::DeleteDuplicates || job == Job::DeleteMaps || job == Job::Blacklist || job == Job::Local) {
			// handled below
		} else if (job == Job::FixDuplicates) {
			moved = FixDuplicates();
			RefreshStates();
		} else {
			if (!scanned_ || !download) ok = Scan();
			if (download && ok && !cancel_) Download();
		}
	} catch (const std::exception& e) {
		Log(true, std::string("Unexpected error: ") + e.what());
	}
	if (job == Job::DeleteMaps || job == Job::Blacklist || job == Job::Local) {
		try {
			if (job == Job::DeleteMaps) DeleteMaps();
			else if (job == Job::Blacklist) ChangeBlacklist();
			BuildLocal();
			if (job == Job::Local) {
				std::lock_guard<std::mutex> lk(mtx_);
				status_ = std::to_string(local_.size()) + " maps in your mods folder.";
			}
		} catch (const std::exception& e) { Log(true, std::string("Unexpected error: ") + e.what()); }
		busy_ = false;
		return;
	}
	if (job == Job::DeleteDuplicates) {
		try {
			DeleteDuplicates();
			BuildLocal();
		} catch (const std::exception& e) { Log(true, std::string("Unexpected error: ") + e.what()); }
		busy_ = false;
		return;
	}
	try { BuildLocal(); } catch (const std::exception& e) { Log(true, std::string("Unexpected error: ") + e.what()); }
	if (job == Job::FixDuplicates) {
		std::string msg = moved ? "Moved " + std::to_string(moved) + " duplicate map folders to " + PathToU8(DuplicatesFolder())
		                        : "No duplicate package names in the mods folder.";
		SetStatus(msg);
		Log(false, msg);
		busy_ = false;
		if (moved && onFinished) onFinished(msg);
		return;
	}

	int installed = 0, done = 0, failed = 0, pending = 0, none = 0, update = 0, dups = 0, black = 0;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& m : maps_) {
			switch (m.state) {
			case MapState::Installed: ++installed; break;
			case MapState::Done: ++done; break;
			case MapState::Failed: ++failed; break;
			case MapState::NoDownload: ++none; break;
			case MapState::Update: ++update; break;
			case MapState::Duplicate: ++dups; break;
			case MapState::Blacklisted: ++black; break;
			default: ++pending; break;
			}
		}
	}
	int secs = (int)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count();
	std::ostringstream s;
	if (cancel_) s << "Stopped. ";
	if (download)
		s << done << " installed now, " << installed << " already there, " << failed << " failed, " << dups
		  << " duplicates skipped, " << black << " blacklisted, " << none << " without download";
	else
		s << installed << " installed, " << pending << " to download, " << update << " updates, " << none
		  << " without download";
	s << " (" << secs / 60 << "m" << secs % 60 << "s)";
	SetStatus(s.str());
	Log(false, s.str());
	busy_ = false;
	if (onFinished) onFinished(s.str());
}

bool Manager::Scan()
{
	SetStatus("Reading the map list (page 1)...");
	auto getWithRetry = [&](const std::string& url, HttpResult& r) {
		std::string body;
		for (int attempt = 0; attempt < 3 && !cancel_; ++attempt) {
			r = HttpResult{};
			body = HttpGetString(url, r, &cancel_);
			if (r.error.empty() || r.status == 404) break;
			std::this_thread::sleep_for(std::chrono::milliseconds(1500 * (attempt + 1)));
		}
		return body;
	};

	HttpResult r;
	std::string first = getWithRetry(std::string(kSiteRoot) + "/maps", r);
	if (!r.error.empty()) { Log(true, "Cannot reach bakkesplugins.com: " + r.error); return false; }
	std::vector<int> ids = ParseMapIds(first);
	std::set<int> seen(ids.begin(), ids.end());
	std::map<int, MapEntry> cards;
	for (auto& c : ParseListCards(first)) cards[c.id] = c;
	int pages = ParsePageCount(first);
	if (pages <= 0) pages = 100; // unknown: stop at the first page that adds nothing
	for (int p = 2; p <= pages && !cancel_; ++p) {
		SetStatus("Reading the map list (page " + std::to_string(p) + " of " + std::to_string(pages) + ")...");
		std::string html = getWithRetry(std::string(kSiteRoot) + "/maps?page=" + std::to_string(p), r);
		if (!r.error.empty()) { Log(true, "List page " + std::to_string(p) + ": " + r.error); continue; }
		size_t before = ids.size();
		for (auto& c : ParseListCards(html)) cards[c.id] = c;
		for (int id : ParseMapIds(html))
			if (seen.insert(id).second) ids.push_back(id);
		if (ids.size() == before && pages == 100) break;
	}
	if (cancel_) return false;
	Log(false, "Found " + std::to_string(ids.size()) + " maps on " + std::to_string(pages) + " pages.");

	// Read every map page for its title and download link.
	std::vector<MapEntry> found(ids.size());
	std::atomic<size_t> next{0}, finished{0};
	auto worker = [&] {
		for (size_t i; (i = next++) < ids.size() && !cancel_;) {
			MapEntry m;
			m.id = ids[i];
			HttpResult rr;
			std::string html = getWithRetry(std::string(kSiteRoot) + "/maps/" + std::to_string(m.id), rr);
			if (rr.error.empty()) ParseMapPage(html, m);
			else {
				m.title = "Map " + std::to_string(m.id);
				Log(true, "Map page " + std::to_string(m.id) + ": " + rr.error);
			}
			auto card = cards.find(m.id);
			if (card != cards.end()) {
				if (m.image.empty()) m.image = card->second.image;
				m.author = card->second.author;
				if (!rr.error.empty() && !card->second.title.empty()) m.title = card->second.title;
			}
			found[i] = m;
			size_t f = ++finished;
			SetStatus("Reading map pages: " + std::to_string(f) + " / " + std::to_string(ids.size()));
		}
	};
	std::vector<std::thread> pool;
	for (int k = 0; k < 4; ++k) pool.emplace_back(worker); // the site answers about one page at a time anyway
	for (auto& t : pool) t.join();
	if (cancel_) return false;

	std::sort(found.begin(), found.end(), [](const MapEntry& a, const MapEntry& b) {
		return Lower(a.title) < Lower(b.title);
	});

	// Folder names: keep the one recorded for maps installed before, then make the rest unique.
	LoadManifest();
	std::map<int, ManifestRow> manifest;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		manifest = manifest_;
	}
	std::set<std::string> used;
	for (auto& m : found) {
		auto it = manifest.find(m.id);
		if (it != manifest.end() && !IsDupRow(it->second.folder)) {
			m.folder = it->second.folder;
			used.insert(Lower(m.folder));
		}
	}
	for (auto& m : found) {
		if (!m.folder.empty()) continue;
		std::string base = SanitizeFolderName(m.title);
		if (base.empty()) base = "Map " + std::to_string(m.id);
		std::string name = base;
		if (used.count(Lower(name))) name = base + " (" + std::to_string(m.id) + ")";
		m.folder = name;
		used.insert(Lower(name));
	}
	{
		std::lock_guard<std::mutex> lk(mtx_);
		maps_ = std::move(found);
		scanned_ = true;
	}
	RefreshStates();
	SaveCatalog();
	return true;
}

void Manager::Download()
{
	fs::path mods = GetModsFolder();
	std::error_code ec;
	if (mods.empty()) { Log(true, "Choose the install folder first."); return; }
	if (!fs::is_directory(mods, ec)) {
		if (fs::is_directory(mods.parent_path(), ec) && fs::create_directory(mods, ec)) {
			Log(false, "Created " + PathToU8(mods));
		} else {
			Log(true, "The install folder does not exist: " + PathToU8(mods));
			return;
		}
	}
	LoadManifest();
	if (FixDuplicates() > 0) LoadManifest();
	RefreshStates();
	{
		auto index = IndexPackages();
		std::lock_guard<std::mutex> lk(installMtx_);
		packages_ = std::move(index);
	}

	std::vector<size_t> queue;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (size_t i = 0; i < maps_.size(); ++i) {
			auto& m = maps_[i];
			if (!onlyIds_.empty() && std::find(onlyIds_.begin(), onlyIds_.end(), m.id) == onlyIds_.end()) continue;
			if (m.state == MapState::Pending || m.state == MapState::Failed ||
			    (m.state == MapState::Update && updateInstalled_)) {
				m.state = MapState::Queued;
				queue.push_back(i);
			}
		}
	}
	if (queue.empty()) { Log(false, "Every available map is already installed."); return; }
	Log(false, "Downloading " + std::to_string(queue.size()) + " maps into " + PathToU8(mods));

	std::atomic<size_t> next{0}, finished{0};
	auto worker = [&] {
		for (size_t q; (q = next++) < queue.size() && !cancel_;) {
			InstallOne(queue[q]);
			size_t f = ++finished;
			SetStatus("Installing maps: " + std::to_string(f) + " / " + std::to_string(queue.size()));
		}
	};
	std::vector<std::thread> pool;
	for (int k = 0; k < workers_; ++k) pool.emplace_back(worker);
	for (auto& t : pool) t.join();

	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& m : maps_)
			if (m.state == MapState::Queued) m.state = MapState::Pending;
	}
	fs::remove_all(mods / kTempDir, ec);
}

void Manager::InstallOne(size_t i)
{
	MapEntry m = GetMap(i);
	fs::path mods = GetModsFolder();
	fs::path tmp = mods / kTempDir;
	fs::path zip = tmp / (std::to_wstring(m.id) + L".zip");
	fs::path stage = tmp / std::to_wstring(m.id);
	std::error_code ec;

	auto fail = [&](const std::string& why) {
		SetMap(i, [&](MapEntry& e) { e.state = MapState::Failed; e.error = why; });
		Log(true, m.title + ": " + why);
		fs::remove(zip, ec);
		fs::remove_all(stage, ec);
	};

	try {
		SetMap(i, [](MapEntry& e) { e.state = MapState::Downloading; e.bytesDone = e.bytesTotal = 0; });
		HttpResult r;
		bool ok = false;
		for (int attempt = 0; attempt < 3; ++attempt) {
			r = HttpResult{};
			ok = HttpDownloadFile(m.url, zip, r, &cancel_, [&](uint64_t done, uint64_t total) {
				SetMap(i, [&](MapEntry& e) { e.bytesDone = done; e.bytesTotal = total; });
			});
			if (ok || r.cancelled || r.status == 404 || r.status == 403 || r.status == 410) break;
			for (int w = 0; w < 20 * (attempt + 1) && !cancel_; ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
		if (!ok) {
			if (r.cancelled || cancel_) {
				SetMap(i, [](MapEntry& e) { e.state = MapState::Pending; e.bytesDone = 0; });
				fs::remove(zip, ec);
				return;
			}
			fail(r.status == 404 ? "the file is missing on the site (HTTP 404)" : r.error);
			return;
		}
		{
			std::lock_guard<std::mutex> lk(mtx_);
			sessionBytes_ += fs::file_size(zip, ec);
		}

		SetMap(i, [](MapEntry& e) { e.state = MapState::Extracting; });
		fs::remove_all(stage, ec);
		std::string err;
		if (!ExtractZip(zip, stage, err)) { fail(err); return; }
		fs::remove(zip, ec);

		// If the zip holds one folder, use what is inside it.
		fs::path root = stage;
		for (;;) {
			std::vector<fs::path> entries;
			for (auto& e : fs::directory_iterator(root)) entries.push_back(e.path());
			if (entries.size() == 1 && fs::is_directory(entries[0])) root = entries[0];
			else break;
		}
		if (!HasAnyFile(root)) { fail("the zip is empty"); return; }
		if (!HasMapFile(root)) Log(false, m.title + ": no .udk/.upk inside, installed as is.");

		// The game rejects two packages with the same file name, so skip maps whose files are taken.
		std::vector<std::wstring> names;
		for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it)
			if (it->is_regular_file() && IsPackage(it->path())) names.push_back(LowerW(it->path().filename().wstring()));
		std::lock_guard<std::mutex> install(installMtx_);
		std::string owner;
		for (auto& n : names) {
			auto hit = packages_.find(n);
			if (hit != packages_.end() && Lower(hit->second) != Lower(m.folder)) { owner = hit->second; break; }
		}
		if (!owner.empty()) {
			fs::remove_all(stage, ec);
			AppendManifest(m.id, m.url, kDupPrefix + owner);
			SetMap(i, [&](MapEntry& e) { e.state = MapState::Duplicate; e.error = "same file as \"" + owner + "\""; });
			Log(false, m.title + ": skipped, same package file as \"" + owner + "\".");
			return;
		}

		fs::path target = mods / U8Path(m.folder);
		fs::remove_all(target, ec);
		fs::rename(root, target, ec);
		if (ec) {
			ec.clear();
			fs::copy(root, target, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
			if (ec) { fail("cannot move into the mods folder: " + ec.message()); return; }
		}
		fs::remove_all(stage, ec);
		for (auto& n : names) packages_[n] = m.folder;
		AppendManifest(m.id, m.url, m.folder);
		SetMap(i, [](MapEntry& e) { e.state = MapState::Done; e.error.clear(); });
		Log(false, "Installed " + m.title);
	} catch (const std::exception& e) {
		fail(e.what());
	}
}

void Manager::DeleteMaps()
{
	fs::path mods = GetModsFolder();
	LoadManifest();
	std::vector<DeleteItem> targets = jobItems_;
	{
		// Fill in what the caller left out: the folder of a map id, the title.
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& t : targets) {
			for (auto& m : maps_)
				if (t.id && m.id == t.id) {
					if (t.name.empty()) t.name = m.folder;
					if (t.title.empty()) t.title = m.title;
				}
			auto row = manifest_.find(t.id);
			if (t.id && t.name.empty() && row != manifest_.end() && !IsDupRow(row->second.folder)) t.name = row->second.folder;
			if (t.title.empty()) t.title = t.name.empty() ? "map " + std::to_string(t.id) : t.name;
		}
	}
	int deleted = 0, failed = 0;
	uint64_t freed = 0;
	for (auto& t : targets) {
		if (cancel_) break;
		SetStatus("Deleting " + t.title + "...");
		std::error_code ec;
		// Only names directly inside the mods folder.
		bool safe = !t.name.empty() && t.name.find_first_of("/\\") == std::string::npos && t.name != "." && t.name != "..";
		fs::path target = mods.empty() || !safe ? fs::path() : mods / U8Path(t.name);
		if (!target.empty() && fs::exists(target, ec)) {
			uint64_t size = fs::is_directory(target, ec) ? FolderSize(target).value_or(0) : fs::file_size(target, ec);
			fs::remove_all(target, ec);
			if (ec) {
				++failed;
				Log(true, "Could not delete \"" + t.name + "\": " + ec.message() +
				              " (the game may be using it: leave that map or close Rocket League, then try again)");
			} else {
				++deleted;
				freed += size;
				Log(false, "Deleted " + t.title);
			}
		}
		if (jobFlag_ && t.id > 0) {
			std::lock_guard<std::mutex> lk(mtx_);
			blacklist_[t.id] = NoTabs(t.title);
		}
	}
	if (jobFlag_) SaveBlacklist();
	RefreshStates();
	char buf[256];
	snprintf(buf, sizeof(buf), "Deleted %d maps (%.1f MB freed)%s%s", deleted, freed / double(1ull << 20),
	         jobFlag_ ? ", blacklisted so they are not downloaded again" : "",
	         failed ? (", " + std::to_string(failed) + " could not be deleted.").c_str() : ".");
	SetStatus(buf);
	Log(failed > 0, buf);
	if (onFinished) onFinished(buf);
}

void Manager::ChangeBlacklist()
{
	int changed = 0;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (int id : jobIds_) {
			if (!jobFlag_) { changed += (int)blacklist_.erase(id); continue; }
			if (blacklist_.count(id)) continue;
			std::string title;
			for (auto& m : maps_)
				if (m.id == id) title = NoTabs(m.title);
			blacklist_[id] = title;
			++changed;
		}
	}
	SaveBlacklist();
	RefreshStates();
	std::string msg = jobFlag_ ? "Blacklisted " + std::to_string(changed) + " maps (files kept, never downloaded again)."
	                           : "Removed " + std::to_string(changed) + " maps from the blacklist; the next download gets them.";
	SetStatus(msg);
	Log(false, msg);
}

static bool IsPicture(const fs::path& p)
{
	std::wstring ext = LowerW(p.extension().wstring());
	return ext == L".jpg" || ext == L".jpeg" || ext == L".png" || ext == L".bmp";
}

void Manager::BuildLocal()
{
	fs::path mods = GetModsFolder();
	std::error_code ec;
	std::vector<LocalMap> out;
	if (!mods.empty() && fs::is_directory(mods, ec)) {
		LoadManifest();
		std::map<int, ManifestRow> manifest;
		std::map<int, MapEntry> site;
		std::map<int, std::string> blacklist;
		{
			std::lock_guard<std::mutex> lk(mtx_);
			manifest = manifest_;
			blacklist = blacklist_;
			for (auto& m : maps_) site[m.id] = m;
		}
		// Which site map is in which folder: the install record first, then the site list.
		std::map<std::string, int> idOf;
		for (auto& [id, m] : site) idOf[Lower(m.folder)] = id;
		for (auto& [id, row] : manifest)
			if (!IsDupRow(row.folder)) idOf[Lower(row.folder)] = id;

		auto add = [&](LocalMap lm) {
			auto it = idOf.find(Lower(lm.name));
			if (it != idOf.end()) {
				lm.id = it->second;
				auto sm = site.find(lm.id);
				if (sm != site.end()) {
					lm.title = sm->second.title;
					lm.author = sm->second.author;
					lm.image = sm->second.image;
					lm.zipUrl = sm->second.url;
				}
				auto row = manifest.find(lm.id);
				if (lm.zipUrl.empty() && row != manifest.end()) lm.zipUrl = row->second.url;
				lm.blacklisted = blacklist.count(lm.id) > 0;
			}
			if (lm.title.empty()) lm.title = lm.name;
			out.push_back(std::move(lm));
		};

		for (auto& d : fs::directory_iterator(mods, ec)) {
			std::wstring fname = d.path().filename().wstring();
			if (fname == kTempDir || (!fname.empty() && fname[0] == L'.')) continue;
			LocalMap lm;
			lm.name = PathToU8(d.path().filename());
			if (d.is_regular_file(ec)) { // a map file put straight into mods
				std::wstring ext = LowerW(d.path().extension().wstring());
				if (ext != L".udk" && ext != L".upk") continue;
				lm.mapFile = PathToU8(d.path());
				lm.fileName = PathToU8(d.path().filename());
				lm.bytes = d.file_size(ec);
				add(std::move(lm));
				continue;
			}
			if (!d.is_directory(ec)) continue;
			// The map to load: a .udk (workshop maps), else the biggest .upk.
			fs::path udk, upk, pic;
			uint64_t upkSize = 0;
			for (auto it = fs::recursive_directory_iterator(d.path(), ec); !ec && it != fs::recursive_directory_iterator();
			     it.increment(ec)) {
				if (!it->is_regular_file(ec)) continue;
				uint64_t size = it->file_size(ec);
				lm.bytes += size;
				std::wstring ext = LowerW(it->path().extension().wstring());
				if (ext == L".udk" && udk.empty()) udk = it->path();
				else if (ext == L".upk" && size > upkSize) { upk = it->path(); upkSize = size; }
				else if (pic.empty() && IsPicture(it->path())) pic = it->path();
			}
			ec.clear();
			if (udk.empty() && upk.empty()) continue; // no map inside
			lm.mapFile = PathToU8(udk.empty() ? upk : udk);
			lm.fileName = PathToU8((udk.empty() ? upk : udk).filename());
			if (!pic.empty()) lm.preview = PathToU8(pic);
			add(std::move(lm));
		}
		std::sort(out.begin(), out.end(), [](const LocalMap& a, const LocalMap& b) { return Lower(a.title) < Lower(b.title); });
	}
	std::lock_guard<std::mutex> lk(mtx_);
	local_ = std::move(out);
	localScanned_ = true;
}

fs::path Manager::DuplicatesFolder()
{
	fs::path mods = GetModsFolder();
	// Outside CookedPCConsole, otherwise the game still sees the files: <rocketleague>\DLeveryMaps_duplicates
	for (fs::path p = mods; !p.empty() && p != p.root_path(); p = p.parent_path())
		if (LowerW(p.filename().wstring()) == L"cookedpcconsole")
			return p.parent_path().parent_path() / L"DLeveryMaps_duplicates";
	return mods.parent_path() / L"DLeveryMaps_duplicates";
}

static const std::string kGameOwner = "the game's own files (CookedPCConsole)";

// Package files of the game itself: everything under CookedPCConsole except the mods folder.
static void ForEachGamePackage(const fs::path& game, const fs::path& mods, const std::function<void(const fs::path&)>& fn)
{
	std::error_code ec;
	if (game.empty()) return;
	std::wstring modsLow = LowerW(mods.lexically_normal().wstring());
	for (auto it = fs::recursive_directory_iterator(game, ec); !ec && it != fs::recursive_directory_iterator();
	     it.increment(ec)) {
		if (it->is_directory(ec)) {
			if (LowerW(it->path().lexically_normal().wstring()) == modsLow) it.disable_recursion_pending();
			continue;
		}
		if (IsPackage(it->path())) fn(it->path());
	}
}

fs::path Manager::GameContentFolder()
{
	for (fs::path p = GetModsFolder().parent_path(); !p.empty() && p != p.root_path(); p = p.parent_path())
		if (LowerW(p.filename().wstring()) == L"cookedpcconsole") return p;
	return {};
}

std::map<std::wstring, std::string> Manager::IndexPackages()
{
	std::map<std::wstring, std::string> index;
	fs::path mods = GetModsFolder();
	std::error_code ec;
	ForEachGamePackage(GameContentFolder(), mods,
	                   [&](const fs::path& f) { index.emplace(LowerW(f.filename().wstring()), kGameOwner); });
	for (auto& d : fs::directory_iterator(mods, ec)) {
		if (!d.is_directory(ec) || d.path().filename() == kTempDir) continue;
		std::string folder = PathToU8(d.path().filename());
		for (auto it = fs::recursive_directory_iterator(d.path(), ec); !ec && it != fs::recursive_directory_iterator();
		     it.increment(ec))
			if (it->is_regular_file(ec) && IsPackage(it->path()))
				index.emplace(LowerW(it->path().filename().wstring()), folder);
	}
	return index;
}

void Manager::DeleteDuplicates()
{
	fs::path dir = DuplicatesFolder();
	std::error_code ec;
	if (!fs::is_directory(dir, ec)) { SetStatus("Nothing to delete."); Log(false, "Nothing to delete."); return; }
	uint64_t bytes = 0;
	int folders = 0, failed = 0;
	for (auto& d : fs::directory_iterator(dir, ec)) {
		uint64_t size = 0;
		for (auto it = fs::recursive_directory_iterator(d.path(), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
			if (it->is_regular_file(ec)) size += it->file_size(ec);
		ec.clear();
		fs::remove_all(d.path(), ec);
		if (ec) { ++failed; Log(true, "Could not delete " + PathToU8(d.path()) + ": " + ec.message()); ec.clear(); continue; }
		++folders;
		bytes += size;
	}
	if (!failed) fs::remove(dir, ec);
	char buf[160];
	snprintf(buf, sizeof(buf), "Deleted %d duplicate map folders (%.2f GB freed).", folders, bytes / double(1ull << 30));
	SetStatus(buf);
	Log(false, buf);
}

int Manager::FixDuplicates()
{
	fs::path mods = GetModsFolder();
	std::error_code ec;
	if (mods.empty() || !fs::is_directory(mods, ec)) return 0;
	LoadManifest();
	std::map<std::string, int> idOfFolder; // folders this plugin installed
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& [id, row] : manifest_)
			if (!IsDupRow(row.folder)) idOfFolder[Lower(row.folder)] = id;
	}
	// Which folders hold each package name. The game's own files come first and always stay.
	std::map<std::wstring, std::vector<std::string>> owners;
	ForEachGamePackage(GameContentFolder(), mods, [&](const fs::path& f) {
		auto& v = owners[LowerW(f.filename().wstring())];
		if (v.empty() || v[0] != kGameOwner) v.insert(v.begin(), kGameOwner);
	});
	for (auto& d : fs::directory_iterator(mods, ec)) {
		if (!d.is_directory(ec) || d.path().filename() == kTempDir) continue;
		std::string folder = PathToU8(d.path().filename());
		for (auto it = fs::recursive_directory_iterator(d.path(), ec); !ec && it != fs::recursive_directory_iterator();
		     it.increment(ec))
			if (it->is_regular_file(ec) && IsPackage(it->path()))
				owners[LowerW(it->path().filename().wstring())].push_back(folder);
	}
	// Keep folders the user put there themselves first, then the oldest upload on the site (lowest id).
	auto rank = [&](const std::string& f) {
		if (f == kGameOwner) return -2;
		auto it = idOfFolder.find(Lower(f));
		return it == idOfFolder.end() ? -1 : it->second;
	};
	std::set<std::string> keep, drop;
	std::map<std::string, std::string> keptInstead;
	for (auto& [name, folders] : owners) {
		if (folders.size() < 2) continue;
		std::sort(folders.begin(), folders.end(), [&](const std::string& a, const std::string& b) { return rank(a) < rank(b); });
		std::string keeper = folders[0];
		for (auto& f : folders)
			if (keep.count(f)) { keeper = f; break; } // already kept for another name
		keep.insert(keeper);
		for (auto& f : folders)
			if (f != keeper) { drop.insert(f); keptInstead[f] = keeper; }
	}
	for (auto& f : keep) drop.erase(f);
	drop.erase(kGameOwner);
	if (drop.empty()) return 0;

	fs::path dupDir = DuplicatesFolder();
	fs::create_directories(dupDir, ec);
	int moved = 0;
	for (auto& f : drop) {
		fs::path from = mods / U8Path(f), to = dupDir / U8Path(f);
		for (int n = 2; fs::exists(to, ec); ++n) to = dupDir / U8Path(f + " (" + std::to_string(n) + ")");
		ec.clear();
		fs::rename(from, to, ec);
		if (ec) {
			ec.clear();
			fs::copy(from, to, fs::copy_options::recursive, ec);
			if (!ec) fs::remove_all(from, ec);
		}
		if (ec) { Log(true, "Could not move duplicate \"" + f + "\": " + ec.message() + " (close Rocket League and try again)"); continue; }
		++moved;
		Log(false, "Duplicate: moved \"" + f + "\" out of the game (same file as \"" + keptInstead[f] + "\").");
		int id = rank(f);
		if (id >= 0) {
			std::string url;
			{
				std::lock_guard<std::mutex> lk(mtx_);
				url = manifest_[id].url;
			}
			AppendManifest(id, url, kDupPrefix + keptInstead[f]);
		}
	}
	return moved;
}

} // namespace dlm
