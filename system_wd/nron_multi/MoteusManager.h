#pragma once

#include <vector>
#include <string> // hey, its me, its fuckity!
#include <optional>
#include <cstddef>
#include <memory>

enum class MotorActionType
{
  Wave,
  TurnHead,
  TurnBody,
  BendDown,
  Spin,
  Walk,
  JogRun,
  GrabObject
};

enum class ActionVariant
{
  None,
  SideToSide,
  LookBothWays
};

struct MotorAction
{
  MotorActionType type;
  ActionVariant variant = ActionVariant::None;
  std::optional<double> duration_seconds;
};

enum class CommunicationState
{
  NotChecked,
  Pending,
  Verified,
  Failed
};

struct ControllerStatus
{
  int can_id;
  bool registered;
  CommunicationState communication_state;
};

class MoteusManager
{
public:
  MoteusManager();
  ~MoteusManager();

  MoteusManager(const MoteusManager&) = delete;
  MoteusManager& operator=(const MoteusManager&) = delete;

  std::vector<ControllerStatus> GetControllerStatus() const;
  bool VerifyControllerCommunication(int can_id);

  bool Initialize(const std::string& config_path = "moteus_config.json");
  bool LoadControllerConfig(const std::string& config_path);
  void Shutdown();

  bool IsInitialized() const;

  bool RegisterController(int can_id);
  bool UnregisterController(int can_id);
  bool HasController(int can_id) const;
  std::size_t ControllerCount() const;

  bool SubmitActions(const std::vector<MotorAction>& actions);

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
  bool LoadControllerConfigInternal(const std::string& config_path);
  bool UnregisterControllerInternal(int can_id);
};
 
