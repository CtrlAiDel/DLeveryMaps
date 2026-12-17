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

// One turn at a time for requests to the site itself (its file CDN is another host): about 55 a minute,
// and none at all while the site asked us to wait.
using Clock = std::chrono::steady_clock;
std::mutex g_turnMtx;
Clock::time_point g_nextTurn, g_pausedUntil;

bool IsSite(const std::string& url) { return url.rfind(std::string(kSiteRoot) + "/", 0) == 0; }

bool WaitTurn(const std::string& url, HttpResult& r, const std::atomic<bool>* cancel)
{
	if (!IsSite(url)) return true;
	for (;;) {
		if (cancel && *cancel) { r.cancelled = true; r.error = "Cancelled"; return false; }
		{
			std::lock_guard<std::mutex> lk(g_turnMtx);
			auto now = Clock::now();
			if (now >= g_nextTurn && now >= g_pausedUntil) {
				g_nextTurn = now + std::chrono::milliseconds(1100);
				return true;
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}
}

void PauseSite(int seconds)
{
	std::lock_guard<std::mutex> lk(g_turnMtx);
	g_pausedUntil = std::max(g_pausedUntil, Clock::now() + std::chrono::seconds(seconds));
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

	ses.h = WinHttpOpen(L"DLeveryMaps/1.8",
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
	if (code == 429 || code == 503) {
		wchar_t buf[64];
		DWORD len = sizeof(buf);
		int secs = 0;
		if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_RETRY_AFTER, WINHTTP_HEADER_NAME_BY_INDEX, buf, &len,
		                        WINHTTP_NO_HEADER_INDEX))
			secs = _wtoi(buf); // 0 when it is a date
		r.retryAfter = secs > 0 ? secs : 60;
		if (IsSite(url)) PauseSite(r.retryAfter);
	}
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
	if (!WaitTurn(url, r, cancel)) return {};
	Handle ses, con, req;
	if (!OpenGet(url, r, ses, con, req)) return {};
	std::string body;
	if (!ReadBody(req.h, r, cancel, [&](const char* d, DWORD n) { body.append(d, n); return true; })) return {};
	return body;
}

bool HttpDownloadFile(const std::string& url, const fs::path& dest, HttpResult& r, const std::atomic<bool>* cancel,
                      const ProgressFn& progress)
{
	if (!WaitTurn(url, r, cancel)) return false;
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

namespace {
// Just enough JSON to read the site's API.
struct Json {
	enum Type { Null, Bool, Number, String, Array, Object } type = Null;
	double number = 0;               // also 1 or 0 for Bool
	std::string text;
	std::vector<std::string> keys;   // Object: names of items
	std::vector<Json> items;         // Array and Object

	const Json& operator[](const char* key) const
	{
		static const Json none;
		for (size_t i = 0; i < keys.size(); ++i)
			if (keys[i] == key) return items[i];
		return none;
	}
};

class JsonReader {
public:
	explicit JsonReader(const std::string& s) : p_(s.data()), end_(s.data() + s.size()) {}
	bool Read(Json& out)
	{
		if (!Value(out, 0)) return false;
		Space();
		return p_ == end_;
	}

private:
	const char *p_, *end_;

	void Space() { while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n')) ++p_; }
	bool Take(char c)
	{
		Space();
		if (p_ >= end_ || *p_ != c) return false;
		++p_;
		return true;
	}
	bool Word(const char* w)
	{
		size_t n = std::strlen(w);
		if ((size_t)(end_ - p_) < n || std::memcmp(p_, w, n) != 0) return false;
		p_ += n;
		return true;
	}
	bool Hex4(unsigned long& v)
	{
		if (end_ - p_ < 4) return false;
		v = 0;
		for (int i = 0; i < 4; ++i, ++p_) {
			if (!std::isxdigit((unsigned char)*p_)) return false;
			v = v * 16 + (std::isdigit((unsigned char)*p_) ? *p_ - '0' : (*p_ | 32) - 'a' + 10);
		}
		return true;
	}
	bool Str(std::string& out)
	{
		if (!Take('"')) return false;
		while (p_ < end_) {
			char c = *p_++;
			if (c == '"') return true;
			if (c != '\\') { out += c; continue; }
			if (p_ >= end_) return false;
			switch (c = *p_++) {
			case 'n': out += '\n'; break;
			case 't': out += '\t'; break;
			case 'r': out += '\r'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'u': {
				unsigned long cp, lo;
				if (!Hex4(cp)) return false;
				if (cp >= 0xD800 && cp < 0xDC00 && end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
					p_ += 2;
					if (!Hex4(lo)) return false;
					cp = lo >= 0xDC00 && lo < 0xE000 ? 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00) : 0xFFFD;
				}
				if (cp >= 0xD800 && cp < 0xE000) cp = 0xFFFD;
				AppendUtf8(out, cp);
				break;
			}
			default: out += c; // quote, backslash, slash
			}
		}
		return false;
	}
	bool Value(Json& v, int depth)
	{
		if (depth > 64) return false;
		Space();
		if (p_ >= end_) return false;
		if (*p_ == '"') { v.type = Json::String; return Str(v.text); }
		if (*p_ == '{' || *p_ == '[') {
			const bool object = *p_++ == '{';
			const char close = object ? '}' : ']';
			v.type = object ? Json::Object : Json::Array;
			if (Take(close)) return true;
			do {
				if (object) {
					v.keys.emplace_back();
					if (!Str(v.keys.back()) || !Take(':')) return false;
				}
				v.items.emplace_back();
				if (!Value(v.items.back(), depth + 1)) return false;
			} while (Take(','));
			return Take(close);
		}
		if (Word("null")) return true;
		if (Word("true")) { v.type = Json::Bool; v.number = 1; return true; }
		if (Word("false")) { v.type = Json::Bool; return true; }
		const char* a = p_;
		while (p_ < end_ && std::strchr("+-.eE0123456789", *p_) && *p_) ++p_;
		if (p_ == a) return false;
		v.type = Json::Number;
		v.number = std::strtod(std::string(a, p_).c_str(), nullptr);
		return true;
	}
};
} // namespace

std::string MapPageUrl(int id)
{
	return std::string(kSiteRoot) + "/rocket-league/maps/" + std::to_string(SiteId(id)); // redirects to the full address
}

bool ParseMapList(const std::string& json, MapList& out)
{
	Json doc;
	if (!JsonReader(json).Read(doc) || (int)doc["format"].number != 1 || doc["maps"].type != Json::Array) return false;
	out.generated = doc["generated"].text.substr(0, 20);
	out.dailyLimit = (int)doc["dailyLimit"].number;
	for (auto& it : doc["maps"].items) {
		int site = (int)it["id"].number;
		if (site <= kSiteIdOffset) continue;
		MapEntry m;
		m.id = MapId(site);
		m.title = Trim(it["title"].text);
		if (m.title.empty()) m.title = "Map " + std::to_string(m.id);
		m.author = Trim(it["author"].text);
		// Pictures and files come from modifyapp.com only, whatever the list says.
		if (it["image"].text.rfind("https://cdn.modifyapp.com/", 0) == 0) m.image = it["image"].text;
		const std::string& file = it["file"].text;
		if (!file.empty() && std::all_of(file.begin(), file.end(), [](char c) { return std::isalnum((unsigned char)c) != 0; }))
			m.url = std::string(kSiteRoot) + "/api/v2/files/" + file + "/download";
		m.key = Lower(it["key"].text);
		m.version = Trim(it["version"].text);
		m.released = it["released"].text;
		m.zipBytes = (uint64_t)std::max(0.0, it["size"].number);
		m.downloads = (uint64_t)std::max(0.0, it["downloads"].number);
		m.votes = std::max(0, (int)it["votes"].number);
		if (m.votes) m.rating = std::min(5.0, std::max(0.0, it["rating"].number));
		out.maps.push_back(std::move(m));
	}
	return !out.maps.empty();
}

const MapEntry* FindMap(const std::string& link, const std::vector<MapEntry>& maps, std::string& why)
{
	std::string s = Lower(Trim(link));
	s = s.substr(0, s.find_first_of("?# \t\r\n"));
	while (!s.empty() && s.back() == '/') s.pop_back();
	why.clear();
	if (s.empty()) { why = "Paste a map link first."; return nullptr; }

	bool newSite = false;
	if (s.find_first_of("/.") != std::string::npos) {
		size_t p = s.find("://");
		if (p != std::string::npos) s.erase(0, p + 3);
		if (s.rfind("www.", 0) == 0) s.erase(0, 4);
		const std::string modify = "modifyapp.com/rocket-league/maps/", old = "bakkesplugins.com/maps/";
		newSite = s.rfind(modify, 0) == 0;
		if (!newSite && s.rfind(old, 0) != 0) {
			why = "This is not a Rocket League map link from modifyapp.com.";
			return nullptr;
		}
		s.erase(0, newSite ? modify.size() : old.size());
		if (!newSite && s.rfind("view/", 0) == 0) s.erase(0, 5);
		s = s.substr(0, s.find('/'));
	}
	// <number>, <key> or <key>-<name>. A key can be made of digits only, so it is tried first.
	std::string code = s.substr(0, s.find('-'));
	for (auto& m : maps)
		if (!code.empty() && m.key == code) return &m;
	if (!s.empty() && s.size() < 9 && s.find_first_not_of("0123456789") == std::string::npos) {
		int n = std::atoi(s.c_str());
		if (!newSite || n > kSiteIdOffset) // small numbers are plugins there
			for (auto& m : maps)
				if (m.id == MapId(n)) return &m;
	}
	why = "This map is not in the list yet. Click \"Refresh list\", or try again in a few days.";
	return nullptr;
}

bool ComesFirst(const MapEntry& a, const MapEntry& b, Order order, bool reverse)
{
	auto unknown = [order](const MapEntry& m) {
		return order == Order::Rating ? m.votes == 0 : order == Order::Newest ? m.released.empty() : order == Order::Size ? m.zipBytes == 0 : order == Order::Creator && m.author.empty();
	};
	if (unknown(a) != unknown(b)) return unknown(b);
	if (reverse) return ComesFirst(b, a, order);
	// A few votes say little: pull the average toward 3.5 as if three more people had voted that.
	auto score = [](const MapEntry& m) { return (m.rating * m.votes + 3.5 * 3) / (m.votes + 3); };
	if (order == Order::Rating && score(a) != score(b)) return score(a) > score(b);
	if (order == Order::Newest && a.released != b.released) return a.released > b.released;
	if (order == Order::Size && a.zipBytes != b.zipBytes) return a.zipBytes > b.zipBytes;
	if (order == Order::Creator) {
		std::string x = Lower(a.author), y = Lower(b.author);
		if (x != y) return x < y;
	}
	if (order != Order::Name && a.downloads != b.downloads) return a.downloads > b.downloads;
	std::string x = Lower(a.title), y = Lower(b.title);
	return x != y ? x < y : a.id < b.id;
}

bool LocalComesFirst(const LocalKey& a, const LocalKey& b, LocalOrder order, bool reverse)
{
	switch (order) {
	case LocalOrder::Played:
		if (a.plays != b.plays) return reverse ? a.plays < b.plays : a.plays > b.plays;
		break;
	case LocalOrder::Favorites:
		if (a.favorite != b.favorite) return reverse ? b.favorite : a.favorite;
		break;
	case LocalOrder::Rating:
	case LocalOrder::Downloads:
	case LocalOrder::Newest:
		if (a.onSite != b.onSite) return a.onSite; // the site knows nothing about the others
		return ComesFirst(a.map, b.map, order == LocalOrder::Rating ? Order::Rating : order == LocalOrder::Newest ? Order::Newest : Order::Downloads, reverse);
	case LocalOrder::Creator: return ComesFirst(a.map, b.map, Order::Creator, reverse);
	case LocalOrder::Size: return ComesFirst(a.map, b.map, Order::Size, reverse);
	case LocalOrder::Name: return ComesFirst(a.map, b.map, Order::Name, reverse);
	}
	return ComesFirst(a.map, b.map, Order::Name);
}

bool CanDownload(MapState s) { return s == MapState::Pending || s == MapState::Failed || s == MapState::Update; }

std::set<int> PickNext(const std::vector<MapEntry>& maps, Order order, bool reverse, int count, bool updates,
                       const std::set<int>& skip, const std::set<int>& extra)
{
	std::vector<const MapEntry*> list;
	for (auto& m : maps)
		if (CanDownload(m.state) && !skip.count(m.id) && (updates || m.state != MapState::Update || extra.count(m.id))) list.push_back(&m);
	std::sort(list.begin(), list.end(), [&](const MapEntry* a, const MapEntry* b) {
		const bool ea = extra.count(a->id) > 0, eb = extra.count(b->id) > 0;
		if (ea != eb) return ea;
		const bool ua = a->state == MapState::Update, ub = b->state == MapState::Update;
		return ua != ub ? ua : ComesFirst(*a, *b, order, reverse);
	});
	std::set<int> out;
	for (auto* m : list)
		if ((int)out.size() < count || extra.count(m->id)) out.insert(m->id);
	return out;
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
	if (code == 0) return true;

	// tar.exe cannot read every zip (Deflate64): start over with our own reader.
	fs::remove_all(destDir, ec);
	fs::create_directories(destDir, ec);
	std::string why;
	if (ExtractZipBuiltIn(zip, destDir, why)) {
		err.clear();
		return true;
	}
	err = "Unzip failed: " + why;
	return false;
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

void ThumbCache::StartThreads()
{
	if (threads_.empty())
		for (int k = 0; k < 2; ++k) threads_.emplace_back([this] { Worker(); });
	cv_.notify_one();
}

bool ThumbCache::Info(int id, PageInfo& out)
{
	std::lock_guard<std::mutex> lk(mtx_);
	auto it = info_.find(id);
	if (it == info_.end()) return false;
	out = it->second;
	return true;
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
	if (src.imageUrl.empty() && src.localFile.empty()) return {};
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
		if (!src.localFile.empty()) {
			ok = ConvertToPng(U8Path(src.localFile), png, 256, err);
		} else {
			HttpResult r;
			ok = HttpDownloadFile(src.imageUrl, dl, r, &cancel_, nullptr) && ConvertToPng(dl, png, 256, err);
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
static const wchar_t* kCatalog = L"maps.json";       // copy of the last list, in the data folder
static const wchar_t* kVersions = L"versions.tsv";   // versions installed, in the data folder
static const wchar_t* kToday = L"today.txt";         // downloads of the day, in the data folder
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
void Manager::StartDownloadNext()
{
	if (busy_) return;
	jobIds_.clear();
	Start(Job::Download);
}

void Manager::StartDownload(const std::vector<int>& ids)
{
	{
		std::lock_guard<std::mutex> lk(mtx_);
		waiting_.insert(ids.begin(), ids.end());
	}
	StartWaiting();
}

void Manager::StartWaiting()
{
	if (busy_) return; // a running download takes them itself when it is done
	{
		std::lock_guard<std::mutex> lk(mtx_);
		if (waiting_.empty()) return;
		jobIds_.assign(waiting_.begin(), waiting_.end());
		waiting_.clear();
	}
	Start(Job::Download);
}

void Manager::Cancel()
{
	cancel_ = true;
	std::lock_guard<std::mutex> lk(mtx_);
	waiting_.clear();
}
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
	LoadToday();
	std::map<int, std::string> versions;
	std::ifstream in(p / kVersions);
	std::string line;
	while (in && std::getline(in, line)) {
		size_t tab = line.find('\t');
		if (tab != std::string::npos) versions[std::atoi(line.c_str())] = Trim(line.substr(tab + 1));
	}
	std::lock_guard<std::mutex> lk(mtx_);
	versions_ = std::move(versions);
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

static std::string LocalDay()
{
	SYSTEMTIME t;
	GetLocalTime(&t);
	char buf[16];
	snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
	return buf;
}

void Manager::LoadToday()
{
	std::lock_guard<std::mutex> lk(mtx_);
	std::ifstream in(data_ / kToday);
	day_.clear();
	today_ = 0;
	if (!(in >> day_ >> today_) || today_ < 0) today_ = 0;
}

int Manager::LeftToday()
{
	std::lock_guard<std::mutex> lk(mtx_);
	return day_ == LocalDay() ? std::max(0, dailyLimit_ - today_) : dailyLimit_;
}

void Manager::CountDownload()
{
	std::lock_guard<std::mutex> lk(mtx_);
	std::string day = LocalDay();
	if (day_ != day) { day_ = day; today_ = 0; }
	++today_;
	if (data_.empty()) return;
	std::error_code ec;
	fs::create_directories(data_, ec);
	std::ofstream(data_ / kToday, std::ios::trunc) << day_ << ' ' << today_ << '\n';
}

void Manager::LoadCatalog()
{
	fs::path dir;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		if (!maps_.empty() || data_.empty()) return;
		dir = data_;
	}
	std::ifstream in(dir / kCatalog, std::ios::binary);
	if (!in) return;
	std::stringstream ss;
	ss << in.rdbuf();
	MapList list;
	if (ParseMapList(ss.str(), list)) UseList(std::move(list));
}

void Manager::UseList(MapList list)
{
	auto& found = list.maps;
	std::sort(found.begin(), found.end(), [](const MapEntry& a, const MapEntry& b) { return ComesFirst(a, b, Order::Name); });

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
		listDate_ = list.generated;
		if (list.dailyLimit > 0) dailyLimit_ = std::min(list.dailyLimit, 100);
	}
	RefreshStates();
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
	s.listDate = listDate_;
	s.waiting = waiting_;
	s.dailyLimit = dailyLimit_;
	s.today = day_ == LocalDay() ? today_ : 0;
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

bool Manager::SameFile(const std::string& recordedUrl, const MapEntry& m)
{
	if (!m.url.empty() && recordedUrl == m.url) return true;
	if (recordedUrl.rfind("https://cdn.bakkesplugins.com/", 0) == 0) {
		// Installed before the move to modifyapp.com: the links differ but the files are the same, unless the
		// map changed since. The first version of this plugin came out that day, so no install is older.
		return m.released < std::string("2026-12-10");
	}
	return false;
}

void Manager::RefreshStates()
{
	std::vector<MapEntry> maps;
	std::map<int, ManifestRow> manifest;
	std::map<int, std::string> blacklist, versions;
	fs::path mods;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		maps = maps_;
		manifest = manifest_;
		blacklist = blacklist_;
		versions = versions_;
		mods = mods_;
	}
	for (auto& m : maps) {
		m.error.clear();
		m.bytesDone = m.bytesTotal = 0;
		std::optional<uint64_t> size;
		if (!mods.empty() && !m.folder.empty()) size = FolderSize(mods / U8Path(m.folder));
		m.diskBytes = size.value_or(0);
		auto ver = versions.find(m.id);
		m.installedVersion = size && ver != versions.end() ? ver->second : std::string();
		if (blacklist.count(m.id)) {
			m.state = MapState::Blacklisted;
			if (size) m.error = "still in the mods folder";
			continue;
		}
		if (m.url.empty()) { m.state = size ? MapState::Installed : MapState::NoDownload; continue; }
		auto dup = manifest.find(m.id);
		if (dup != manifest.end() && IsDupRow(dup->second.folder) && SameFile(dup->second.url, m)) {
			m.state = MapState::Duplicate;
			m.error = "same file as \"" + dup->second.folder.substr(kDupPrefix.size()) + "\"";
			continue;
		}
		bool installed = size.has_value();
		auto it = manifest.find(m.id);
		if (!installed) m.state = MapState::Pending;
		else if (it != manifest.end() && !SameFile(it->second.url, m)) m.state = MapState::Update;
		else m.state = MapState::Installed;
	}
	std::lock_guard<std::mutex> lk(mtx_);
	maps_ = std::move(maps);
}

void Manager::ScanOnce()
{
	if (autoScanned_ || scanned_ || cancel_) return;
	autoScanned_ = true;
	try {
		if (Scan()) BuildLocal();
	} catch (const std::exception& e) { Log(true, std::string("Unexpected error: ") + e.what()); }
}

void Manager::Run(Job job)
{
	auto t0 = std::chrono::steady_clock::now();
	const bool download = job == Job::Download;
	bool ok = true;
	int moved = 0;
	try {
		LoadCatalog(); // does nothing once there is a list
		if (job == Job::DeleteDuplicates || job == Job::DeleteMaps || job == Job::Blacklist || job == Job::Local) {
			// handled below
		} else if (job == Job::FixDuplicates) {
			moved = FixDuplicates();
			RefreshStates();
		} else {
			if (!scanned_ || !download) ok = Scan();
			if (download && !ok && !cancel_) { // the saved list does the job too
				std::lock_guard<std::mutex> lk(mtx_);
				ok = !maps_.empty();
			}
			if (download && ok && !cancel_) Download();
			while (download && ok && !cancel_) { // maps clicked in the meantime
				{
					std::lock_guard<std::mutex> lk(mtx_);
					if (waiting_.empty()) break;
					jobIds_.assign(waiting_.begin(), waiting_.end());
					waiting_.clear();
				}
				Download();
			}
		}
	} catch (const std::exception& e) {
		Log(true, std::string("Unexpected error: ") + e.what());
	}
	if (job == Job::DeleteMaps || job == Job::Blacklist || job == Job::Local) {
		try {
			if (job == Job::DeleteMaps) DeleteMaps();
			else if (job == Job::Blacklist) ChangeBlacklist();
			BuildLocal();
			if (job == Job::Local) ScanOnce();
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
		ScanOnce(); // this job runs when the plugin loads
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
		  << " duplicates skipped. " << LeftToday() << " more maps allowed today";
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
	SetStatus("Reading the map list...");
	HttpResult r;
	std::string json;
	for (int attempt = 0; attempt < 3 && !cancel_; ++attempt) {
		r = HttpResult{};
		json = HttpGetString(listUrl_, r, &cancel_);
		if (r.error.empty() || r.cancelled || r.status == 404) break;
		for (int w = 0; w < 15 * (attempt + 1) && !cancel_; ++w) std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
	if (cancel_) return false;
	MapList list;
	if (r.error.empty() && !ParseMapList(json, list)) r.error = "the file could not be read";
	if (!r.error.empty()) {
		bool have;
		{
			std::lock_guard<std::mutex> lk(mtx_);
			have = !maps_.empty();
		}
		Log(true, "Cannot get the map list from DLeveryMaps.aidellm.com: " + r.error + "." +
		              (have ? " Using the last one saved." : " Try \"Refresh list\" again later."));
		return false;
	}
	size_t count = list.maps.size();
	std::string date = list.generated.substr(0, 10);
	UseList(std::move(list));
	fs::path dir;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		scanned_ = true;
		dir = data_;
	}
	Log(false, "Map list of " + date + ": " + std::to_string(count) + " maps.");
	if (!dir.empty()) {
		std::error_code ec;
		fs::create_directories(dir, ec);
		fs::path tmp = dir / L"maps.json.tmp";
		bool saved;
		{
			std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
			out << json;
			saved = out.good();
		}
		if (saved) {
			fs::remove(dir / kCatalog, ec);
			fs::rename(tmp, dir / kCatalog, ec);
			fs::remove(dir / L"maps.tsv", ec); // the list of older versions
		}
	}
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
	std::set<int> done;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& m : maps_)
			if (m.state == MapState::Done) done.insert(m.id);
	}
	RefreshStates();
	{
		std::lock_guard<std::mutex> lk(mtx_);
		for (auto& m : maps_)
			if (m.state == MapState::Installed && done.count(m.id)) m.state = MapState::Done;
	}
	{
		auto index = IndexPackages();
		std::lock_guard<std::mutex> lk(installMtx_);
		packages_ = std::move(index);
	}

	const int left = LeftToday();
	std::vector<size_t> queue;
	size_t wanted = 0;
	{
		std::lock_guard<std::mutex> lk(mtx_);
		const bool chosen = !jobIds_.empty();
		std::set<int> ids(jobIds_.begin(), jobIds_.end());
		for (size_t i = 0; i < maps_.size(); ++i) {
			auto& m = maps_[i];
			if (chosen && !ids.count(m.id)) continue;
			if (m.state == MapState::Pending || m.state == MapState::Failed ||
			    (m.state == MapState::Update && (updateInstalled_ || chosen)))
				queue.push_back(i);
		}
		const Order order = order_;
		const bool reverse = reverse_;
		std::sort(queue.begin(), queue.end(), [&](size_t a, size_t b) {
			bool ua = maps_[a].state == MapState::Update, ub = maps_[b].state == MapState::Update;
			return ua != ub ? ua : ComesFirst(maps_[a], maps_[b], order, reverse);
		});
		wanted = queue.size();
		if ((int)queue.size() > left) queue.resize(left);
		for (size_t i : queue) maps_[i].state = MapState::Queued;
	}
	if (!wanted) { Log(false, jobIds_.empty() ? "Every available map is already installed." : "Nothing to download in this selection."); return; }
	if (queue.empty()) { Log(false, "Today's maps are all downloaded. Come back tomorrow for more."); return; }
	Log(false, "Downloading " + std::to_string(queue.size()) + " maps into " + PathToU8(mods) +
	               (wanted > queue.size() ? " (" + std::to_string(wanted - queue.size()) + " more to get on the next days)" : ""));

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
			if (m.state == MapState::Queued) m.state = m.diskBytes ? MapState::Update : MapState::Pending;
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
			if (r.retryAfter > 600) break;
			for (int w = 0; w < 20 * (attempt + 1) && !cancel_; ++w)
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
		if (!ok) {
			if (r.cancelled || cancel_) {
				SetMap(i, [](MapEntry& e) { e.state = e.diskBytes ? MapState::Update : MapState::Pending; e.bytesDone = 0; });
				fs::remove(zip, ec);
				return;
			}
			fail(r.status == 404 ? "the file is missing on the site (HTTP 404)" : r.error);
			if (r.retryAfter) {
				Log(true, "modifyapp.com's request limit is reached. Try again in " + std::to_string(r.retryAfter / 60 + 1) + " minutes.");
				cancel_ = true;
			}
			return;
		}
		{
			std::lock_guard<std::mutex> lk(mtx_);
			sessionBytes_ += fs::file_size(zip, ec);
		}
		CountDownload();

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
		{
			std::lock_guard<std::mutex> lk(mtx_);
			versions_[m.id] = m.version; // later rows win when the file is read back
			if (!data_.empty()) std::ofstream(data_ / kVersions, std::ios::app | std::ios::binary) << m.id << '\t' << NoTabs(m.version) << '\n';
		}
		uint64_t disk = FolderSize(target).value_or(0);
		SetMap(i, [&](MapEntry& e) { e.state = MapState::Done; e.error.clear(); e.installedVersion = m.version; e.diskBytes = disk; });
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
	                           : "Removed " + std::to_string(changed) + " maps from the blacklist; they can be downloaded again.";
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
					lm.update = sm->second.state == MapState::Update;
					lm.version = sm->second.installedVersion;
					lm.newVersion = sm->second.version;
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
