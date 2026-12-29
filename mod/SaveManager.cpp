#include "pch.h"
#include "SaveManager.h"

#include <Windows.h>
#include <ShlObj.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    double SteadyNowSec()
    {
        return std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
}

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
    RecoverInterruptedProfile();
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

bool SaveManager::MoveFileSafe(const std::string& src, const std::string& dst)
{
    std::error_code ec;
    fs::rename(src, dst, ec);
    if (!ec)
        return true;

    ec.clear();
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec)
        return false;
    fs::remove(src, ec);
    return !ec;
}

void SaveManager::RecoverInterruptedProfile()
{
    if (saveDir_.empty())
        return;

    std::error_code ec;
    fs::path root(saveDir_);
    fs::path marker = root / "AP_Profiles" / "_active_profile.txt";
    if (!fs::exists(marker, ec))
        return;

    std::string prevProfile;
    {
        std::ifstream in(marker);
        std::getline(in, prevProfile);
    }
    prevProfile = SanitizeName(prevProfile);

    // Move orphaned AP *.sav files from SaveGames back to their profile folder
    fs::path prevProfileDir = root / "AP_Profiles" / prevProfile;
    fs::create_directories(prevProfileDir, ec);
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            MoveFileSafe(entry.path().string(), (prevProfileDir / entry.path().filename()).string());
        }
    }

    // Restore vanilla saves from _vanilla_hold back to SaveGames
    fs::path vanillaHold = root / "AP_Profiles" / "_vanilla_hold";
    if (fs::exists(vanillaHold, ec))
    {
        for (const auto& entry : fs::directory_iterator(vanillaHold, ec))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".sav")
            {
                MoveFileSafe(entry.path().string(), (root / entry.path().filename()).string());
            }
        }
    }

    fs::remove(marker, ec);
}

void SaveManager::EnsureProtectedVanillaBackup()
{
    if (saveDir_.empty())
        return;

    std::error_code ec;
    fs::path root(saveDir_);
    if (!fs::exists(root, ec))
        return;

    fs::path protectedDir = root / "AP_Backups" / "_vanilla_initial";
    if (fs::exists(protectedDir, ec))
        return;

    fs::create_directories(protectedDir, ec);
    if (ec)
        return;

    size_t copied = 0;
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            fs::copy_file(entry.path(), protectedDir / entry.path().filename(),
                fs::copy_options::overwrite_existing, ec);
            if (!ec)
                ++copied;
        }
    }
    if (copied == 0)
        fs::remove_all(protectedDir, ec);
}

bool SaveManager::CreateRollingBackup(const std::string& tag, double minIntervalSec)
{
    if (saveDir_.empty())
        return false;

    double nowSec = SteadyNowSec();
    if (minIntervalSec > 0.0 && lastBackupSec_ > 0.0 && (nowSec - lastBackupSec_) < minIntervalSec)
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

    lastBackupSec_ = nowSec;
    PruneOldBackups(backupsRoot.string(), 10);
    return true;
}

void SaveManager::PruneOldBackups(const std::string& backupsRoot, size_t maxKeep)
{
    std::error_code ec;
    std::vector<fs::directory_entry> dirs;
    for (const auto& entry : fs::directory_iterator(backupsRoot, ec))
    {
        if (!entry.is_directory())
            continue;
        std::string name = entry.path().filename().string();
        // Never prune protected initial vanilla backup
        if (!name.empty() && name[0] == '_')
            continue;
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
    else
        RecoverInterruptedProfile();

    std::error_code ec;
    fs::path root(saveDir_);
    fs::create_directories(root, ec);

    // Protect initial vanilla snapshot permanently and take a rolling pre_ap backup
    EnsureProtectedVanillaBackup();
    CreateRollingBackup("pre_ap");

    fs::path vanillaHold = root / "AP_Profiles" / "_vanilla_hold";
    fs::path profileDir = root / "AP_Profiles" / profileKey;
    fs::path marker = root / "AP_Profiles" / "_active_profile.txt";
    fs::create_directories(vanillaHold, ec);
    fs::create_directories(profileDir, ec);

    // Move current vanilla *.sav files into _vanilla_hold
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            MoveFileSafe(entry.path().string(), (vanillaHold / entry.path().filename()).string());
        }
    }

    // Write crash-recovery marker before placing AP saves into root
    {
        std::ofstream out(marker, std::ios::trunc);
        if (out.is_open())
            out << profileKey << "\n";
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
    fs::path marker = root / "AP_Profiles" / "_active_profile.txt";
    fs::create_directories(profileDir, ec);

    // Save current AP *.sav back to profileDir
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".sav")
        {
            MoveFileSafe(entry.path().string(), (profileDir / entry.path().filename()).string());
        }
    }

    // Move vanilla saves back
    if (fs::exists(vanillaHold, ec))
    {
        for (const auto& entry : fs::directory_iterator(vanillaHold, ec))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".sav")
            {
                MoveFileSafe(entry.path().string(), (root / entry.path().filename()).string());
            }
        }
    }

    fs::remove(marker, ec);
    profileActive_ = false;
    activeProfile_.clear();
}
