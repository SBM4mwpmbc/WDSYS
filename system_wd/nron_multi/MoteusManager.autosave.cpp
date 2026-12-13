#include "MoteusManager.h"
#include <iostream>
#include <stdio.h>

MoteusManager::MoteusManager()
{
  initialized = false;
}

bool MoteusManager::Initialize()
{
  if (initialized)
  {
    std::cerr << "[WDSYS MOTEUSMANAGER] already initaliz\n";
    return true;
  }

  printf("[WDSYS MOTEUSMANAGER] initializing..\n");

  // todo: do actual moteus transport


  printf("[WDSYS MOTEUSMANAGER] INIT PENDING TRANSPORT\N");

  return false;
}

void MoteusManager::Shutdown()
{
  if (!initialized)
  {
    return;
  }

  std::cout << "[WDSYS MOTEUSMANAGER] Shutting down.\n";

  // transport shut

  initialized = false;

  printf("[WDSYS MOTEUSMANAGER] Shutdown complete\n");
}

bool MoteusManager::IsInitialized() const
{
  return initialized;
}

bool MoteusManager::SubmitActions(const std::vector<MotorAction>& actions)
{
  if (!initialized)
  {
    std::cerr << "[WDSYS MOTEUS] error: notinit\n";
    return false;
  }

  if (actions.empty())
  {
    return true;
  }

  // action exec

  return true;
}
