#pragma once

#include <string>

class SaveManager
{
public:
    SaveManager();

    // Returns %LOCALAPPDATA%\EnderLilies\Saved\SaveGames (or empty if unavailable).
    std::string GetSaveDir() const { return saveDir_; }

    // Create a timestamped rolling backup of all *.sav files into SaveGames/AP_Backups/ (keeps last 10).
    bool CreateRollingBackup(const std::string& tag = "auto");

    // Isolate an Archipelago profile (slot + seed): backs up vanilla saves if not already active,
    // swaps in AP_Profiles/<profileKey>/ saves, and restores vanilla saves on RestoreVanilla().
    bool ActivateProfile(const std::string& slotName, const std::string& seedStr);
    void RestoreVanilla();

    bool IsProfileActive() const { return profileActive_; }
    std::string GetActiveProfileName() const { return activeProfile_; }

private:
    std::string saveDir_;
    bool profileActive_ = false;
    std::string activeProfile_;

    void PruneOldBackups(const std::string& backupsRoot, size_t maxKeep);
    static std::string SanitizeName(const std::string& input);
};
