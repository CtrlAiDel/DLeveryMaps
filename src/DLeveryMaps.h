#pragma once
#include "bakkesmod/plugin/bakkesmodplugin.h"
#include "bakkesmod/plugin/PluginSettingsWindow.h"
#include "bakkesmod/wrappers/ImageWrapper.h"

#include "Core.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <mutex>
#include <string>

constexpr auto plugin_version = "1.5.0";

class DLeveryMaps : public BakkesMod::Plugin::BakkesModPlugin, public BakkesMod::Plugin::PluginSettingsWindow
{
public:
	void onLoad() override;
	void onUnload() override;

	void RenderSettings() override;
	std::string GetPluginName() override { return "DLeveryMaps"; }
	void SetImGuiContext(uintptr_t ctx) override;

private:
	void ApplyPath();
	void BrowseForFolder();
	void LoadSettings();
	void SaveSettings();
	void RenderMapList(const dlm::Snapshot& s);
	void RenderLocalList(const dlm::Snapshot& s, bool favoritesOnly);
	void RenderBubble();
	void ShowBubble(const std::string& text, bool good);
	void LoadFavorites();
	void SaveFavorites();
	void SetFavorite(const std::string& name, bool on);
	void RenderSiteList(const dlm::Snapshot& s);
	void RenderDeletePopup(const dlm::Snapshot& s);
	void* ThumbTexture(const std::string& key, const dlm::ThumbSource& src);
	void PlayMap(const dlm::LocalMap& m);
	void CopyText(const std::string& text, const std::string& what);

	dlm::Manager mgr_;
	std::filesystem::path settingsFile_;
	char pathBuf_[1024] = {};
	char filterBuf_[128] = {};
	int workers_ = 3;
	bool updateInstalled_ = true;
	int mode_ = 0;              // 0: your maps, 1: all maps on the site, 2: favorites
	std::set<std::string> favorites_; // map names under mods, saved in favorites.txt
	std::string bubble_;
	bool bubbleGood_ = true;
	float bubbleX_ = 0, bubbleY_ = 0;
	double bubbleUntil_ = 0;
	int view_ = 0;              // site list filter, see kViews in DLeveryMaps.cpp
	bool showPictures_ = true;
	bool blacklistOnDelete_ = true;
	std::set<int> selected_;    // map ids (site list)
	std::set<std::string> localSel_; // names under mods (your maps)
	std::vector<std::pair<dlm::DeleteItem, uint64_t>> pendingDelete_; // what the delete popup shows
	std::string notice_;
	double noticeUntil_ = 0;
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
