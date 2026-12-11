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

constexpr auto plugin_version = "1.1.0";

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
	void RenderDeletePopup(const dlm::Snapshot& s);
	void* ThumbTexture(const dlm::MapEntry& m);

	dlm::Manager mgr_;
	std::filesystem::path settingsFile_;
	char pathBuf_[1024] = {};
	char filterBuf_[128] = {};
	int workers_ = 3;
	bool updateInstalled_ = true;
	int view_ = 0;              // map list filter, see kViews in DLeveryMaps.cpp
	bool showPictures_ = true;
	bool blacklistOnDelete_ = true;
	std::set<int> selected_;    // map ids
	int lastClicked_ = -1;      // row index, for shift-click ranges
	bool openDeletePopup_ = false;

	dlm::ThumbCache thumbs_;
	struct Texture {
		std::shared_ptr<ImageWrapper> img;
		double lastUsed = 0;
	};
	std::map<int, Texture> textures_;
	int texturesLoadedThisFrame_ = 0;
	bool pathConfirmed_ = false; // the user has saved a folder at least once

	std::mutex pickMtx_;
	std::string picked_;
	bool hasPicked_ = false;
	std::atomic<bool> browsing_{false};
};
