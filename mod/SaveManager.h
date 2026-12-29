#pragma once

#include <string>

class SaveManager
{
public:
    SaveManager();

    // Returns %LOCALAPPDATA%\EnderLilies\Saved\SaveGames (or empty if unavailable).
    std::string GetSaveDir() const { return saveDir_; }

    // Create a timestamped rolling backup of all *.sav files into SaveGames/AP_Backups/ (keeps last 10).
    // When minIntervalSec > 0, skips if another backup occurred within that many seconds.
    bool CreateRollingBackup(const std::string& tag = "auto", double minIntervalSec = 0.0);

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
    double lastBackupSec_ = 0.0;

    void RecoverInterruptedProfile();
    void EnsureProtectedVanillaBackup();
    void PruneOldBackups(const std::string& backupsRoot, size_t maxKeep);
    static std::string SanitizeName(const std::string& input);
    static bool MoveFileSafe(const std::string& src, const std::string& dst);
};
