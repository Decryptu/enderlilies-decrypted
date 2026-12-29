#pragma once

#include <string>
#include <vector>

class ApClient;
class SaveManager;

namespace Overlay
{
    void Initialize(ApClient* client, SaveManager* saveManager);
    void Shutdown();
    bool IsVisible();
    void SetVisible(bool visible);
    bool IsMiniHudVisible();
    void SetMiniHudVisible(bool visible);
    void RecordTransition(const std::string& fromRoom, const std::string& toRoom);
    void UpdateRoomProgress(const std::string& roomName, size_t clearedInRoom, size_t totalInRoom);
}
