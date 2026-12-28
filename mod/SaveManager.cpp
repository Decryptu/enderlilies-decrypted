#include "pch.h"
#include "SaveManager.h"

#include <Windows.h>
#include <ShlObj.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

SaveManager::SaveManager()
{
    PWSTR localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData)
    {
        fs::path p(localAppData);
        CoTaskMemFree(localAppData);
        p /= "EnderLilies";
        p /= "Saved";
        p /= "SaveGames";
        saveDir_ = p.string();
    }
}

std::string SaveManager::SanitizeName(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (char c : input)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_')
        {
            out.push_back(c);
        }
        else
        {
            out.push_back('_');
        }
    }
    if (out.empty())
        out = "default";
    if (out.size() > 40)
        out.resize(40);
    return out;
}

bool SaveManager::CreateRollingBackup(const std::string& tag)
{
    if (saveDir_.empty())
        return false;

    std::error_code ec;
    fs::path root(saveDir_);
    if (!fs::exists(root, ec))
        return false;

    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &t);

    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y%m%d_%H%M%S") << "_" << SanitizeName(tag);

    fs::path backupsRoot = root / "AP_Backups";
    fs::path destDir = backupsRoot / oss.str();
    fs::create_directories(destDir, ec);
    if (ec)
        return false;

    size_t copied = 0;
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            fs::copy_file(entry.path(), destDir / entry.path().filename(),
                fs::copy_options::overwrite_existing, ec);
            if (!ec)
                ++copied;
        }
    }

    if (copied == 0)
    {
        fs::remove_all(destDir, ec);
        return false;
    }

    PruneOldBackups(backupsRoot.string(), 10);
    return true;
}

void SaveManager::PruneOldBackups(const std::string& backupsRoot, size_t maxKeep)
{
    std::error_code ec;
    std::vector<fs::directory_entry> dirs;
    for (const auto& entry : fs::directory_iterator(backupsRoot, ec))
    {
        if (entry.is_directory())
            dirs.push_back(entry);
    }
    if (dirs.size() <= maxKeep)
        return;

    std::sort(dirs.begin(), dirs.end(), [](const fs::directory_entry& a, const fs::directory_entry& b) {
        return a.path().filename().string() < b.path().filename().string();
    });

    size_t toRemove = dirs.size() - maxKeep;
    for (size_t i = 0; i < toRemove; ++i)
        fs::remove_all(dirs[i].path(), ec);
}

bool SaveManager::ActivateProfile(const std::string& slotName, const std::string& seedStr)
{
    if (saveDir_.empty())
        return false;

    std::string profileKey = SanitizeName(slotName) + "_" + SanitizeName(seedStr.substr(0, 12));
    if (profileActive_ && activeProfile_ == profileKey)
        return true;

    if (profileActive_)
        RestoreVanilla();

    std::error_code ec;
    fs::path root(saveDir_);
    fs::create_directories(root, ec);

    // Always snapshot vanilla saves before isolating
    CreateRollingBackup("pre_ap");

    fs::path vanillaHold = root / "AP_Profiles" / "_vanilla_hold";
    fs::path profileDir = root / "AP_Profiles" / profileKey;
    fs::create_directories(vanillaHold, ec);
    fs::create_directories(profileDir, ec);

    // Move current vanilla *.sav files into _vanilla_hold
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            fs::rename(entry.path(), vanillaHold / entry.path().filename(), ec);
        }
    }

    // Restore any existing saves for this AP profile
    for (const auto& entry : fs::directory_iterator(profileDir, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            fs::copy_file(entry.path(), root / entry.path().filename(),
                fs::copy_options::overwrite_existing, ec);
        }
    }

    profileActive_ = true;
    activeProfile_ = profileKey;
    return true;
}

void SaveManager::RestoreVanilla()
{
    if (!profileActive_ || saveDir_.empty())
        return;

    std::error_code ec;
    fs::path root(saveDir_);
    fs::path vanillaHold = root / "AP_Profiles" / "_vanilla_hold";
    fs::path profileDir = root / "AP_Profiles" / activeProfile_;
    fs::create_directories(profileDir, ec);

    // Save current AP *.sav back to profileDir
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            fs::copy_file(entry.path(), profileDir / entry.path().filename(),
                fs::copy_options::overwrite_existing, ec);
            fs::remove(entry.path(), ec);
        }
    }

    // Move vanilla saves back
    if (fs::exists(vanillaHold, ec))
    {
        for (const auto& entry : fs::directory_iterator(vanillaHold, ec))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".sav")
            {
                fs::rename(entry.path(), root / entry.path().filename(), ec);
            }
        }
    }

    profileActive_ = false;
    activeProfile_.clear();
}
