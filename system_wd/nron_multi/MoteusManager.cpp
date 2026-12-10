#include "MoteusManager.h"
#include "moteus.h"

#include <iostream>
#include <unordered_map>
#include <memory>
#include <exception>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <unordered_set>
#include <vector>
#include <string>
#include <mutex>
#include <cstdint>
#include <stdexcept>
#include <limits>

namespace moteus = mjbots::moteus;

static constexpr std::size_t MAX_CONTROLLERS = 25;
static constexpr std::size_t MAX_ACTIONS_PER_BATCH = 32;
static constexpr double MAX_ACTION_DURATION = 60.0;

struct MoteusManager::Impl
{
  struct VerificationState
  {
    std::mutex mutex;
    std::unordered_map<int, CommunicationState> communication_states;
    std::unordered_map<int, std::uint64_t> generations;

    std::uint64_t next_generation = 1;
  };
  
  std::shared_ptr<moteus::Transport> transport;
  std::unordered_map<int, std::shared_ptr<moteus::Controller>> controllers;
  std::shared_ptr<VerificationState> verification_state = std::make_shared<VerificationState>();
  bool RegisterControllerInternal(int can_id);
  mutable std::mutex mutex;
  std::mutex lifecycle_mutex;
};

MoteusManager::MoteusManager()
  : impl(std::make_unique<Impl>())
{
}

MoteusManager::~MoteusManager() = default;

bool MoteusManager::Initialize(const std::string& config_path)
{

  std::lock_guard<std::mutex> lifecycle_lock(impl->lifecycle_mutex);
  
  {
    std::lock_guard<std::mutex> lock(impl->mutex);

    if (impl->transport)
    {
      std::cerr << "[WDSYS MOTEUS] alr init\n";
      return true;
    }

    std::cout << "[WDSYS MOTEUS] initfunc\n";

    try
    {
      impl->transport = moteus::Controller::MakeSingletonTransport({});

      if (!impl->transport)
      {
	     std::cerr << "[WDSYS MOTEUS] error: transport cret fail\n";
	     return false;
      }
    }
    catch (const std::exception& e)
    {
      std::cerr << "[WDSYS MOTEUS] error init: " << e.what() << '\n';
      return false;
    }
  }

  std::cout << "[WDSYS MOTEUS] Transport created\n";

  if (!LoadControllerConfigInternal(config_path))
  {
    std::cerr << "[WDSYS MOTEUS] error: controller-config fail\n";

    // replicate a mini version of shutdown to prevent a deadlock
    {
      std::lock_guard<std::mutex> lock(impl->mutex);

      impl->controllers.clear();
      impl->transport.reset();

      std::lock_guard<std::mutex> state_lock(impl->verification_state->mutex);

      impl->verification_state->communication_states.clear();
      impl->verification_state->generations.clear();
    }
    
    return false;
  }

  return true;
}

bool MoteusManager::LoadControllerConfig(const std::string& config_path)
{
  std::lock_guard<std::mutex> lifecycle_lock(impl->lifecycle_mutex);

  return LoadControllerConfigInternal(config_path);
}

bool MoteusManager::LoadControllerConfigInternal(const std::string& config_path)
{
  using json = nlohmann::json;

  std::ifstream file(config_path);

    if (!file.is_open())
    {
        std::cerr << "[WDSYS MOTEUS] error: config-miss\n";
        return false;
    }

    std::vector<int> registered_ids;

    try
    {
        json config;
        file >> config;

        if (!config.is_object() || !config.contains("controllers") || !config["controllers"].is_array())
        {
            std::cerr << "[WDSYS MOTEUS] error: bad config-format\n";
            return false;
        }

        std::unordered_set<int> configured_ids;

        // validate entire config before doing crap
        for (const auto& entry : config["controllers"])
        {
            if (!entry.is_number_integer())
            {
                std::cerr << "[WDSYS MOTEUS] error: bad can_id entry\n";
                return false;
            }

            const int can_id = entry.get<int>();

            if (can_id < 1 || can_id > 127)
            {
                std::cerr << "[WDSYS MOTEUS] error: can_id rangeout\n";
                return false;
            }

            if (!configured_ids.insert(can_id).second)
            {
                std::cerr << "[WDSYS MOTEUS] error: dup can_id\n";
                return false;
            }

            if (HasController(can_id))
            {
                std::cerr << "[WDSYS MOTEUS] error: can_id reg alr\n";
                return false;
            }
        }

        if (configured_ids.size() > MAX_CONTROLLERS || ControllerCount() + configured_ids.size() > MAX_CONTROLLERS)
        {
            std::cerr << "[WDSYS MOTEUS] error: controller-limit\n";
            return false;
        }

        // register only after everything passed valdi
	registered_ids.reserve(configured_ids.size());

        for (const int can_id : configured_ids)
        {
            if (!impl->RegisterControllerInternal(can_id))
            {
                std::cerr << "[WDSYS MOTEUS] error: reg-fail, rollback\n";

                for (const int registered_id : registered_ids)
                {
                    UnregisterControllerInternal(registered_id);
                }

                return false;
            }

            registered_ids.push_back(can_id);
        }

        std::cout << "[WDSYS MOTEUS] CONFIG LOADED: " << ControllerCount() << " CONTROLLER(S)\n";

        return true;
    }
    catch (const std::exception& e)
    {
      for (const int registered_id : registered_ids)
      {
	UnregisterControllerInternal(registered_id);
      }
      
      std::cerr << "[WDSYS MOTEUS] error: config prse fail: " << e.what() << '\n';

      return false;
    }
}


void MoteusManager::Shutdown()
{
  std::lock_guard<std::mutex> lifecycle_lock(impl->lifecycle_mutex);
  std::lock_guard<std::mutex> lock(impl->mutex);
  std::lock_guard<std::mutex> state_lock(impl->verification_state->mutex);

  if (!impl->transport && impl->controllers.empty() && impl->verification_state->communication_states.empty() && impl->verification_state->generations.empty())
  {
    return;
  }

  std::cout << "[WDSYS MOTEUS] Shutting down\n";

  impl->controllers.clear();
  impl->transport.reset();

  {
    impl->verification_state->communication_states.clear();
    impl->verification_state->generations.clear();
  }

  std::cout << "[WDSYS MOTEUS] Shutdown complete\n";
}

bool MoteusManager::IsInitialized() const
{
  std::lock_guard<std::mutex> lock(impl->mutex);
  return static_cast<bool>(impl->transport);
}

bool MoteusManager::HasController(int can_id) const
{
  std::lock_guard<std::mutex> lock(impl->mutex);

  auto it = impl->controllers.find(can_id);
  return it != impl->controllers.end() && it->second != nullptr;
}

std::size_t MoteusManager::ControllerCount() const
{
  std::lock_guard<std::mutex> lock(impl->mutex);
  return impl->controllers.size();
}

std::vector<ControllerStatus> MoteusManager::GetControllerStatus() const
{
  std::vector<ControllerStatus> status;

  std::lock_guard<std::mutex> controller_lock(impl->mutex);
  std::lock_guard<std::mutex> state_lock(impl->verification_state->mutex);

  status.reserve(impl->controllers.size());

  for (const auto& [can_id, controller] : impl->controllers)
  {
    auto it = impl->verification_state->communication_states.find(can_id);

    const CommunicationState communication_state = controller != nullptr && it != impl->verification_state->communication_states.end() ? it->second : CommunicationState::Failed;

    status.push_back({can_id, controller != nullptr, communication_state});
  }

  return status;
}

bool MoteusManager::RegisterController(int can_id)
{
  std::lock_guard<std::mutex> lifecycle_lock(impl->lifecycle_mutex);
  return impl->RegisterControllerInternal(can_id);
}

bool MoteusManager::Impl::RegisterControllerInternal(int can_id)
{
    if (can_id < 1 || can_id > 127)
  {
    std::cerr << "[WDSYS MOTEUS] error: bad can_id\n";
    return false;
  }
    
  std::lock_guard<std::mutex> lock(mutex);

  if (!transport)
  {
    std::cerr << "[WDSYS MOTEUS] error: noinit\n";
    return false;
  }

  if (controllers.find(can_id) != controllers.end())
  {
    std::cerr << "[WDSYS MOTEUS] error: controller-reg alr\n";
    return false;
  }

  if (controllers.size() >= MAX_CONTROLLERS)
  {
    std::cerr << "[WDSYS MOTEUS] error: controller-limit reach\n";
    return false;
  }

  try
  {
    moteus::Controller::Options options;
    options.id = can_id;
    options.transport = transport;

    auto controller = std::make_shared<moteus::Controller>(options);

    std::lock_guard<std::mutex> state_lock(verification_state->mutex);

    auto& state = *verification_state;

    if (state.next_generation == std::numeric_limits<std::uint64_t>::max())
    {
      std::cerr << "[WDSYS MOTEUS] error: gen-counter exhausted\n";
      return false;
    }

    bool verification_inserted = false;
    bool generation_inserted = false;

    try
    {
      verification_inserted = state.communication_states.emplace(can_id, CommunicationState::NotChecked).second;
      if (!verification_inserted)
      {
	throw std::runtime_error("verif state already exists");
      }

	generation_inserted = state.generations.emplace(can_id, state.next_generation).second;
	if (!generation_inserted)
	{
	  throw std::runtime_error("gen already exists");
	}

	auto result = controllers.emplace(can_id, std::move(controller));

	if (!result.second)
	{
	  throw std::runtime_error("controller already exists");
	}

	++state.next_generation;
    }
    catch (const std::exception& e)
    {
      if (verification_inserted)
      {
	state.communication_states.erase(can_id);
      }

      if (generation_inserted)
      {
	state.generations.erase(can_id);
      }

      std::cout << "[WDSYS MOTEUS] controller-alloc fail: " << e.what() << '\n';
      return false;
    }
	
  }
  catch (const std::exception& e)
  {
    std::cerr << "[WDSYS MOTEUS] error: controller-reg fail: " << e.what() << '\n';
    return false;
  }

  std::cout << "[WDSYS MOTEUS] registered controller " << can_id << '\n';
  return true;
}

bool MoteusManager::UnregisterController(int can_id)
{
  std::lock_guard<std::mutex> lifecycle_lock(impl->lifecycle_mutex);

  return UnregisterControllerInternal(can_id);
}

bool MoteusManager::UnregisterControllerInternal(int can_id)
{

  if (can_id < 1 || can_id > 127)
  {
    std::cerr << "[WDSYS MOTEUS] error: bad can_id\n";
    return false;
  }
  
  std::lock_guard<std::mutex> lock(impl->mutex);

  auto it = impl->controllers.find(can_id);

  if (it == impl->controllers.end())
  {
    std::cerr << "[WDSYS MOTEUS] error: controller-reg false\n";
    return false;
  }

  impl->controllers.erase(it);

  {
    std::lock_guard<std::mutex> state_lock(impl->verification_state->mutex);
    impl->verification_state->communication_states.erase(can_id);
    impl->verification_state->generations.erase(can_id);
  }

  std::cout << "[WDSYS MOTEUS] Unregistered controller " << can_id << '\n';
  return true;
}

bool MoteusManager::SubmitActions(const std::vector<MotorAction>& actions)
{
    // check init
    {
      std::lock_guard<std::mutex> lock(impl->mutex);

      if (!impl->transport)
      {
	     std::cerr << "[WDSYS MOTEUS] error: noinit\n";
	     return false;
      }
    }

    // remove empty batches
    if (actions.empty())
    {
        std::cerr << "[WDSYS MOTEUS] error: empty-batch\n";
        return false;
    }

    // prevent excessive batches
    if (actions.size() > MAX_ACTIONS_PER_BATCH)
    {
        std::cerr << "[WDSYS MOTEUS] error: action-batch oversized\n";
        return false;
    }

    // validate every action before accepting crap
    for (const auto& action : actions)
    {
        // validate actions
        switch (action.type)
        {
            case MotorActionType::Wave:
            case MotorActionType::TurnHead:
            case MotorActionType::TurnBody:
            case MotorActionType::BendDown:
            case MotorActionType::Spin:
            case MotorActionType::Walk:
            case MotorActionType::JogRun:
            case MotorActionType::GrabObject:
                break;

            default:
                std::cerr << "[WDSYS MOTEUS] error: unknown action-type\n";
                return false;
        }

        // turnhead only supports variants (rn)
        if (action.type == MotorActionType::TurnHead)
        {
            switch (action.variant)
            {
                case ActionVariant::None:
                case ActionVariant::SideToSide:
                case ActionVariant::LookBothWays:
                    break;

                default:
                    std::cerr << "[WDSYS MOTEUS] error: bad head-variant\n";
                    return false;
            }
        }
        else if (action.variant != ActionVariant::None)
        {
            std::cerr << "[WDSYS MOTEUS] error: variant-unsupported\n";
            return false;
        }

        // validate opt dur
        if (action.duration_seconds.has_value())
        {
            double duration = action.duration_seconds.value();

            if (!std::isfinite(duration) || duration <= 0.0 || duration > MAX_ACTION_DURATION)
            {
                std::cerr << "[WDSYS MOTEUS] error: bad action-dur\n";
                return false;
            }
        }
    }

    std::cout << "[WDSYS MOTEUS] ACCEPTED " << actions.size() << " ACTION(S)\n";

    return true;
}

bool MoteusManager::VerifyControllerCommunication(int can_id)
{
  if (can_id < 1 || can_id > 127)
  {
    std::cerr << "[WDSYS MOTEUS] error: bad can_id\n";
    return false;
  }
  
  std::shared_ptr<moteus::Controller> controller;
  auto state = impl->verification_state;

  std::uint64_t generation = 0;

  {
    std::lock_guard<std::mutex> lock(impl->mutex);

    auto it = impl->controllers.find(can_id);

    if (it == impl->controllers.end() || !it->second)
    {
      std::cerr << "[WDSYS MOTEUS] error: controller-reg no\n";
      return false;
    }

    controller = it->second;

    std::lock_guard<std::mutex> state_lock(state->mutex);

    auto generation_it = state->generations.find(can_id);

    if (generation_it == state->generations.end())
    {
      std::cerr << "[WDSYS MOTEUS] error: controller-gen missing\n";
      return false;
    }

    auto communication_it = state->communication_states.find(can_id);

    if (communication_it == state->communication_states.end())
    {
      std::cerr << "[WDSYS MOTEUS] error: communication-state missing\n";
      return false;
    }

    if (communication_it->second == CommunicationState::Pending)
    {
      std::cerr << "[WDSYS MOTEUS] error: verif alr-pend\n";
      return false;
    }

    generation = generation_it->second;
    communication_it->second = CommunicationState::Pending;
  }

  try
  {
    auto result = std::make_shared<moteus::Controller::Result>();
    controller->AsyncQuery(result.get(), [result, controller, state, can_id, generation](int error) {
      std::lock_guard<std::mutex> lock(state->mutex);

      auto it = state->generations.find(can_id);

      if (it == state->generations.end() || it->second != generation)
      {
	     return;
      }

      auto communication_it = state->communication_states.find(can_id);

      if (communication_it == state->communication_states.end())
      {
	return;
      }

      communication_it->second = (error == 0) ? CommunicationState::Verified : CommunicationState::Failed;

      if (error == 0)
      {
	     std::cout << "[WDSYS MOTEUS] Controller " << can_id << " communication verified\n";
      }
      else
      {
	    std::cerr << "[WDSYS MOTEUS] Controller " << can_id << " verif-fail: " << error << '\n';
      }
    });
  }
  catch (const std::exception& e)
  {
    std::cerr << "[WDSYS MOTEUS] error: querysubmiss fail: " << e.what() << '\n';

    {
      std::lock_guard<std::mutex> lock(state->mutex);

      auto generation_it = state->generations.find(can_id);
      auto communication_it = state->communication_states.find(can_id);

      if (generation_it != state->generations.end() && generation_it->second == generation && communication_it != state->communication_states.end())
      {
	communication_it->second = CommunicationState::Failed;
      }
    }
    return false;
  }

  return true;
}

