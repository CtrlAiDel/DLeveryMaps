#pragma once
// DLeveryMaps core: read the map list from modifyapp.com, download every map zip and
// extract each one into its own folder of the Rocket League "mods" folder.
// No BakkesMod dependency here, so it can be tested from a console program.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace dlm {

namespace fs = std::filesystem;

// The maps moved from bakkesplugins.com to modifyapp.com in December 2026. Only the site's public API
// is used (scraping its pages is against its terms), at a pace below its limits.
inline const char* kSiteRoot = "https://modifyapp.com";

// Every map kept its place in the move: modifyapp.com id = bakkesplugins.com id + 99999. The plugin goes on using
// the bakkesplugins.com numbers, so install records, blacklists and pictures from older versions stay valid.
constexpr int kSiteIdOffset = 99999;
inline int SiteId(int id) { return id + kSiteIdOffset; }
// Accepts either number.
inline int MapId(int anyId) { return anyId > kSiteIdOffset ? anyId - kSiteIdOffset : anyId; }
std::string MapPageUrl(int id);

enum class MapState {
	Pending,      // known, not downloaded yet
	NoDownload,   // the site has no download for this map
	Installed,    // already in the mods folder
	Update,       // installed, but the site has a newer file
	Queued,
	Downloading,
	Extracting,
	Done,         // installed during this session
	Failed,
	Duplicate,    // its package file name is already used by another installed map
	Blacklisted,  // the user deleted it and does not want it downloaded again
};
const char* StateName(MapState s);

struct MapEntry {
	int id = 0;          // see kSiteIdOffset
	std::string title;   // UTF-8
	std::string url;     // zip url, empty if the site has none or it was not read yet (see detailed)
	std::string publicId; // the site's short id, used to read the map's details
	std::string updated;  // when the site last changed the map (ISO 8601, UTC)
	std::string released; // when the file behind url was published
	bool detailed = false; // url and released are known
	std::string folder;  // folder name under mods (UTF-8)
	std::string image;   // preview picture url, empty if none
	std::string author;
	uint64_t diskBytes = 0; // size of its folder in the mods folder
	MapState state = MapState::Pending;
	std::string error;
	uint64_t bytesDone = 0;
	uint64_t bytesTotal = 0;
};

// A map in the mods folder (what the player has), matched to the site when possible.
struct LocalMap {
	std::string name;     // folder (or loose map file) under mods, UTF-8
	std::string title;    // site title, else the folder name
	std::string author;
	std::string image;    // site picture url, if known
	std::string zipUrl;   // site download link, if known
	std::string mapFile;  // full path (UTF-8) of the .udk/.upk to load
	std::string fileName; // just the file name of mapFile, e.g. LethMinigolf3Final.upk
	std::string preview;  // full path (UTF-8) of a picture inside the folder, if any
	int id = 0;           // map id (see kSiteIdOffset), 0 when unknown
	uint64_t bytes = 0;
	bool blacklisted = false;
};

// Something to delete: a map id, a name under mods, or both.
struct DeleteItem {
	int id = 0;
	std::string name;
	std::string title;
};

// ---- HTTP (WinHTTP) ----
struct HttpResult {
	int status = 0;
	std::string error;
	bool cancelled = false;
	int retryAfter = 0; // seconds the site asked to wait (HTTP 429 or 503)
};
using ProgressFn = std::function<void(uint64_t done, uint64_t total)>;
std::string HttpGetString(const std::string& url, HttpResult& r, const std::atomic<bool>* cancel);
bool HttpDownloadFile(const std::string& url, const fs::path& dest, HttpResult& r,
                      const std::atomic<bool>* cancel, const ProgressFn& progress);

// ---- Parsing ----
// One page of the map list (JSON): appends its maps, and sets how many there are in all. False when unreadable.
bool ParseMapList(const std::string& json, std::vector<MapEntry>& out, int& total);
// The details of one map (JSON): fills in its download link.
bool ParseMapDetails(const std::string& json, MapEntry& out);
std::string SanitizeFolderName(const std::string& utf8);

// ---- Files ----
fs::path U8Path(const std::string& s);
std::string PathToU8(const fs::path& p);
// Finds the mods folder: the Workshop Map Loader setting first, then the game's own folder.
fs::path DetectModsFolder(const fs::path& bakkesmodPath);
bool ExtractZip(const fs::path& zip, const fs::path& destDir, std::string& err);
// Decodes any picture Windows can read and writes it as a PNG at most maxWidth pixels wide.
bool ConvertToPng(const fs::path& in, const fs::path& out, unsigned maxWidth, std::string& err);

// ---- Preview pictures ----
// Title and creator of a site map.
struct PageInfo {
	std::string title, author;
};

// Where a preview comes from: a picture url, or a file on disk.
struct ThumbSource {
	std::string imageUrl;
	std::string localFile; // UTF-8
};

// Makes small previews of the maps in the background, into <folder>\<key>.png.
class ThumbCache {
public:
	~ThumbCache();
	void SetFolder(const fs::path& p);
	// The PNG when it is on disk; otherwise queues it (newest request first) and returns empty.
	// key: letters, digits, '_' and '-' only.
	fs::path Get(const std::string& key, const ThumbSource& src);
	// Title and creator of map <id>, when an older version of the plugin saved them.
	bool Info(int id, PageInfo& out);

private:
	void Worker();
	enum class St { Queued, Ready, Failed };
	std::mutex mtx_;
	std::condition_variable cv_;
	fs::path folder_;
	std::map<std::string, St> state_;
	std::vector<std::pair<std::string, ThumbSource>> queue_; // back = next
	std::map<int, PageInfo> info_;   // from <folder>\info.tsv
	void StartThreads();
	std::vector<std::thread> threads_;
	bool stop_ = false;
	std::atomic<bool> cancel_{false};
};

// ---- Manager ----
struct LogLine {
	bool error;
	std::string text;
};

struct Snapshot {
	std::vector<MapEntry> maps;
	std::vector<LogLine> log;
	std::vector<LocalMap> local; // the player's maps
	bool localScanned = false;
	std::string status;
	bool busy = false;
	bool scanned = false;
	bool fromCache = false; // the list was read from the last scan saved on disk
	uint64_t sessionBytes = 0;
	size_t blacklisted = 0;
};

class Manager {
public:
	~Manager();

	void SetModsFolder(const fs::path& p);
	fs::path GetModsFolder();
	static constexpr int kMaxWorkers = 10;
	void SetWorkers(int n) { workers_ = n < 1 ? 1 : (n > kMaxWorkers ? kMaxWorkers : n); }
	void SetUpdateInstalled(bool b) { updateInstalled_ = b; }
	// Where the blacklist and the saved map list live (bakkesmod\data\DLeveryMaps). Reads the blacklist.
	void SetDataFolder(const fs::path& p);
	// Testing aid: when not empty, only these map ids are downloaded.
	void SetOnlyIds(const std::vector<int>& ids) { onlyIds_ = ids; }

	// Both run in the background; they do nothing if a job is already running.
	void StartScan();
	void StartDownloadAll(); // scans first when needed
	// Rocket League refuses two package files with the same name anywhere under CookedPCConsole
	// ("Ambiguous package name"). Keeps one of each and moves the other folders out of the game.
	void StartFixDuplicates();
	// Permanently deletes what FixDuplicates moved to DuplicatesFolder().
	void StartDeleteDuplicates();
	// Deletes the folders of these maps from the mods folder; with blacklist, they are never downloaded again.
	void StartDeleteMaps(const std::vector<int>& ids, bool blacklist);
	void StartDelete(const std::vector<DeleteItem>& items, bool blacklist);
	// Lists the maps in the mods folder (Snapshot::local).
	void StartLocalScan();
	// Adds to or removes from the blacklist without touching any file.
	void StartBlacklist(const std::vector<int>& ids, bool on);
	fs::path BlacklistFile();
	// Where duplicate folders are moved: <rocketleague>\DLeveryMaps_duplicates.
	fs::path DuplicatesFolder();
	void Stop();             // cancels and waits
	void Cancel() { cancel_ = true; } // cancels without waiting
	bool Busy() const { return busy_; }

	Snapshot GetSnapshot();
	void ClearLog();

	// Called (from a worker thread) when a job finishes.
	std::function<void(const std::string& summary)> onFinished;

private:
	enum class Job { Scan, Download, FixDuplicates, DeleteDuplicates, DeleteMaps, Blacklist, Local };
	void DeleteDuplicates();
	void DeleteMaps();
	void ChangeBlacklist();
	void BuildLocal();
	void LoadBlacklist();
	void SaveBlacklist();
	void LoadCatalog();
	void SaveCatalog();
	// The game's CookedPCConsole folder when the mods folder is inside it (its files must never be shadowed).
	fs::path GameContentFolder();
	void Start(Job job);
	void Run(Job job);
	int FixDuplicates(); // returns the number of folders moved
	// lower-case package file name -> folder name (UTF-8) for everything in the mods folder
	std::map<std::wstring, std::string> IndexPackages();
	bool Scan();
	// Names, creators and pictures of the player's maps come from the site's list: reads it once when there is
	// none yet, or only one saved from bakkesplugins.com.
	void RefreshOldList();
	// GET on the site, with retries; waits when the site asks to.
	std::string SiteGet(const std::string& url, HttpResult& r);
	// Reads a map's download link. False (and r.error) when the site did not answer.
	bool ReadDetails(MapEntry& m, HttpResult& r);
	// True when the site's file is the one this record was made from.
	static bool SameFile(const std::string& recordedUrl, const MapEntry& m);
	void Download();
	void InstallOne(size_t index);
	void RefreshStates();
	void LoadManifest();
	void AppendManifest(int id, const std::string& url, const std::string& folder);
	void Log(bool error, const std::string& text);
	void SetStatus(const std::string& s);
	void SetMap(size_t i, const std::function<void(MapEntry&)>& fn);
	MapEntry GetMap(size_t i);

	struct ManifestRow { std::string url, folder; };

	std::mutex mtx_;
	std::vector<MapEntry> maps_;
	std::map<int, ManifestRow> manifest_;
	std::vector<LogLine> log_;
	std::string status_ = "Idle";
	fs::path mods_;
	bool scanned_ = false;
	bool autoScanned_ = false; // see RefreshOldList
	uint64_t sessionBytes_ = 0;

	std::thread thread_;
	std::atomic<bool> busy_{false};
	std::atomic<bool> cancel_{false};
	std::atomic<int> workers_{3};
	std::atomic<bool> updateInstalled_{true};
	std::vector<int> onlyIds_;

	fs::path data_;
	std::map<int, std::string> blacklist_;  // id -> title (for people reading the file)
	std::vector<int> jobIds_;
	std::vector<DeleteItem> jobItems_;
	std::vector<LocalMap> local_;
	bool localScanned_ = false;
	bool jobFlag_ = false; // DeleteMaps: blacklist too; Blacklist: add (true) or remove

	std::mutex installMtx_;                            // guards packages_ while installing
	std::map<std::wstring, std::string> packages_;
};

} // namespace dlm
