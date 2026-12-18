#pragma once
#include "bakkesmod/plugin/bakkesmodplugin.h"
#include "bakkesmod/plugin/PluginSettingsWindow.h"
#include "bakkesmod/plugin/PluginWindow.h"
#include "bakkesmod/wrappers/ImageWrapper.h"

#include "Core.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <mutex>
#include <string>

constexpr auto plugin_version = "1.9.0";

class DLeveryMaps : public BakkesMod::Plugin::BakkesModPlugin,
                    public BakkesMod::Plugin::PluginSettingsWindow,
                    public BakkesMod::Plugin::PluginWindow
{
public:
	void onLoad() override;
	void onUnload() override;

	void RenderSettings() override;
	std::string GetPluginName() override { return "DLeveryMaps"; }
	void SetImGuiContext(uintptr_t ctx) override;

	// Its own window too, opened with a key (F4 by default) through "togglemenu dleverymaps".
	void Render() override;
	std::string GetMenuName() override { return "dleverymaps"; }
	std::string GetMenuTitle() override { return "DLeveryMaps"; }
	bool ShouldBlockInput() override;
	bool IsActiveOverlay() override { return true; }
	void OnOpen() override { windowOpen_ = true; }
	void OnClose() override { windowOpen_ = false; waitingForKey_ = false; }

private:
	void ApplyPath();
	void BrowseForFolder();
	void DownloadLink(const std::string& link);
	void DownloadOne(const dlm::MapEntry& m, const dlm::Snapshot& s);
	void LoadSettings();
	void SaveSettings();
	void RenderLocalList(const dlm::Snapshot& s, bool favoritesOnly);
	void RenderBubble();
	void ShowBubble(const std::string& text, bool good);
	void LoadFavorites();
	void SaveFavorites();
	void SetFavorite(const std::string& name, bool on);
	void SetOrder(int order, bool reverse);
	void RenderSiteList(const dlm::Snapshot& s, bool picking);
	void UpdatePicks(const dlm::Snapshot& s);
	void SetPick(int id, bool on);
	void LoadPlays();
	void RenderDeletePopup(const dlm::Snapshot& s);
	void* ThumbTexture(const std::string& key, const dlm::ThumbSource& src);
	void PlayMap(const dlm::LocalMap& m);
	void CopyText(const std::string& text, const std::string& what);
	void ApplyBind(const std::string& oldKey, bool force);
	void RenderBindSection();
	void RenderHeader(const dlm::Snapshot& s);
	void RenderTabs(const dlm::Snapshot& s);
	void RenderTopTabs(const dlm::Snapshot& s);
	void RenderMapArea(const dlm::Snapshot& s);
	void RenderDownloadTab(const dlm::Snapshot& s);
	void RenderAbout(const dlm::Snapshot& s);
	void RenderSettingsTab(const dlm::Snapshot& s);
	void RenderDuplicates(const dlm::Snapshot& s);
	void RenderLog(const dlm::Snapshot& s);
	void DownloadNext(const dlm::Snapshot& s);
	bool Toolbar(float y, const char* const* orders, const char* const* reversed, int n, int& order, bool& reverse);
	void LocalMenu(const dlm::LocalMap& m, const std::string& title, bool fav, const dlm::Snapshot& s, bool& play);
	void SiteMenu(const dlm::MapEntry& m, const dlm::Snapshot& s, const dlm::LocalMap* own);

	dlm::Manager mgr_;
	std::filesystem::path settingsFile_;
	char pathBuf_[1024] = {};
	char filterBuf_[128] = {};
	char linkBuf_[512] = {};    // "Download one map" box
	std::string linkMsg_;       // its answer
	bool linkOk_ = true;
	int workers_ = 3;
	bool updateInstalled_ = true;
	int mode_ = 0;              // maps shown: 0 my maps, 1 all maps on the site, 2 favorites, 3 get new maps
	int topTab_ = 0;            // upper panel: 0 download, 1 settings, 2 duplicates, 3 log, 4 about, 5 hidden
	bool forceTab_ = false;     // topTab_ was set by the code: select its tab
	int layout_ = 0;            // map lists: 0 cards, 1 table
	std::set<std::string> favorites_; // map names under mods, saved in favorites.txt
	std::string bubble_;
	bool bubbleGood_ = true;
	float bubbleX_ = 0, bubbleY_ = 0;
	double bubbleUntil_ = 0;
	int view_ = 0;              // site list filter, see kViews in DLeveryMaps.cpp
	int order_ = 0;             // dlm::Order: site list and downloads
	bool reverse_ = false;      // the other way round
	int localOrder_ = 0;        // dlm::LocalOrder: your maps and favorites
	bool localReverse_ = false;
	std::set<int> picks_;       // maps checked for the next download, see dlm::PickNext
	std::set<int> pickSkip_, pickExtra_; // unchecked and checked by the player
	std::string picksFor_;      // what picks_ was made from
	bool bigWindow_ = false;    // the window got its bigger size once (since 1.8.0)
	std::mutex playsMtx_;       // plays_ changes on the game's thread
	std::map<std::string, int> plays_; // map name under mods -> times played from here, saved in plays.txt
	bool showPictures_ = true;
	bool blacklistOnDelete_ = true;
	bool windowOpen_ = false;
	std::string openKey_ = "F4";  // key bound to "togglemenu dleverymaps", empty for none
	std::string bindConflict_;    // what openKey_ already does, when it is bound to something else
	bool waitingForKey_ = false;  // the Bind button was clicked: the next key pressed becomes openKey_
	std::vector<std::pair<std::string, int>> keyIndex_; // key name -> FName index, for IsKeyPressed
	std::set<int> selected_;    // map ids (site list)
	std::set<std::string> localSel_; // names under mods (your maps)
	std::vector<std::pair<dlm::DeleteItem, uint64_t>> pendingDelete_; // what the delete popup shows
	int lastClicked_ = -1;      // row index, for shift-click ranges
	bool openDeletePopup_ = false;

	dlm::ThumbCache thumbs_;
	struct Texture {
		std::shared_ptr<ImageWrapper> img;
		double lastUsed = 0;
	};
	std::map<std::string, Texture> textures_;
	int texturesLoadedThisFrame_ = 0;
	bool pathConfirmed_ = false; // the user has saved a folder at least once

	std::mutex pickMtx_;
	std::string picked_;
	bool hasPicked_ = false;
	std::atomic<bool> browsing_{false};
};
