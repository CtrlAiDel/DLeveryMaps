#pragma once
// DLeveryMaps core: scrape bakkesplugins.com/maps, download every map zip and
// extract each one into its own folder of the Rocket League "mods" folder.
// No BakkesMod dependency here, so it can be tested from a console program.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dlm {

namespace fs = std::filesystem;

inline const char* kSiteRoot = "https://bakkesplugins.com";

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
};
const char* StateName(MapState s);

struct MapEntry {
	int id = 0;
	std::string title;   // UTF-8
	std::string url;     // zip url, empty if the site has none
	std::string folder;  // folder name under mods (UTF-8)
	MapState state = MapState::Pending;
	std::string error;
	uint64_t bytesDone = 0;
	uint64_t bytesTotal = 0;
};

// ---- HTTP (WinHTTP) ----
struct HttpResult {
	int status = 0;
	std::string error;
	bool cancelled = false;
};
using ProgressFn = std::function<void(uint64_t done, uint64_t total)>;
std::string HttpGetString(const std::string& url, HttpResult& r, const std::atomic<bool>* cancel);
bool HttpDownloadFile(const std::string& url, const fs::path& dest, HttpResult& r,
                      const std::atomic<bool>* cancel, const ProgressFn& progress);

// ---- Parsing ----
std::vector<int> ParseMapIds(const std::string& html);
int ParsePageCount(const std::string& html);
bool ParseMapPage(const std::string& html, MapEntry& out);
std::string HtmlDecode(const std::string& s);
std::string SanitizeFolderName(const std::string& utf8);

// ---- Files ----
fs::path U8Path(const std::string& s);
std::string PathToU8(const fs::path& p);
// Finds the mods folder: the Workshop Map Loader setting first, then the game's own folder.
fs::path DetectModsFolder(const fs::path& bakkesmodPath);
bool ExtractZip(const fs::path& zip, const fs::path& destDir, std::string& err);

// ---- Manager ----
struct LogLine {
	bool error;
	std::string text;
};

struct Snapshot {
	std::vector<MapEntry> maps;
	std::vector<LogLine> log;
	std::string status;
	bool busy = false;
	bool scanned = false;
	uint64_t sessionBytes = 0;
};

class Manager {
public:
	~Manager();

	void SetModsFolder(const fs::path& p);
	fs::path GetModsFolder();
	void SetWorkers(int n) { workers_ = n < 1 ? 1 : (n > 6 ? 6 : n); }
	void SetUpdateInstalled(bool b) { updateInstalled_ = b; }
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
	enum class Job { Scan, Download, FixDuplicates, DeleteDuplicates };
	void DeleteDuplicates();
	// The game's CookedPCConsole folder when the mods folder is inside it (its files must never be shadowed).
	fs::path GameContentFolder();
	void Start(Job job);
	void Run(Job job);
	int FixDuplicates(); // returns the number of folders moved
	// lower-case package file name -> folder name (UTF-8) for everything in the mods folder
	std::map<std::wstring, std::string> IndexPackages();
	bool Scan();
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
	uint64_t sessionBytes_ = 0;

	std::thread thread_;
	std::atomic<bool> busy_{false};
	std::atomic<bool> cancel_{false};
	std::atomic<int> workers_{3};
	std::atomic<bool> updateInstalled_{true};
	std::vector<int> onlyIds_;

	std::mutex installMtx_;                            // guards packages_ while installing
	std::map<std::wstring, std::string> packages_;
};

} // namespace dlm
