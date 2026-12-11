#pragma once
#include "bakkesmod/plugin/bakkesmodplugin.h"
#include "bakkesmod/plugin/PluginSettingsWindow.h"

#include "Core.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>

constexpr auto plugin_version = "1.0.0";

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

	dlm::Manager mgr_;
	std::filesystem::path settingsFile_;
	char pathBuf_[1024] = {};
	char filterBuf_[128] = {};
	int workers_ = 3;
	bool updateInstalled_ = true;
	bool onlyMissing_ = false;
	bool pathConfirmed_ = false; // the user has saved a folder at least once

	std::mutex pickMtx_;
	std::string picked_;
	bool hasPicked_ = false;
	std::atomic<bool> browsing_{false};
};
