#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

struct Service
{
  std::string name;
  std::string location;
  bool essential;
};

std::vector<Service> services;

void RegisterServices()
{
  services.clear();
  
  services.push_back({"digest_reg", "/WDSYS/system_wd/services/digest_reg.exe", true});
  services.push_back({"regmgmt", "/WDSYS/system_wd/services/regmgmt.exe", true});
  services.push_back({"WDSYS_Bot", "/WDSYS/api_sys/char_mind/WDSYS_Bot.exe", true});
}

bool LaunchService(const Service& service)
{
  std::string command = "wine \"" + service.location + "\" &";

  std::cout << "[WDINITHOST] launching: " << service.name << '\n';

  int result = std::system(command.c_str());

  if (result != 0)
  {
    std::cerr << "[WDINITHOST] error: lnch fail: " << service.name << '\n';
    return false;
  }

  return true;
}

bool IsSetupComplete()
{
  std::ifstream file("/WDSYS/system_wd/krnl/setup.dat");

  if (!file.is_open())
  {
    return false;
  }

  std::string line;

  while (std::getline(file, line))
  {
    if (line == "setup-complete")
    {
      return true;
    }
  }

  return false;
}

bool LaunchSetup()
{
  Service setupService = {
    "setup",
    "/WDSYS/system_wd/krnl/setup.exe",
    true
  };

  std::cout << "[WDINITHOST] WDSYS setup is incomplete\n";
  std::cout << "[WDINITHOST] launching setup..\n";

  return LaunchService(setupService);
}

bool InitializeServices()
{
  if (!IsSetupComplete())
  {
    return LaunchSetup();
  }

  std::cout << "[WDINITHOST] Setup complete. Starting essential services\n";

  RegisterServices();

  for (const Service& service : services)
  {
    if (service.essential)
    {
      if (!LaunchService(service))
      {
	std::cerr << "[WDINITHOST] error: lnch-srvce fail: " << service.name << '\n';
	return false;
      }
    }
  }

  return true;
}

bool LaunchByName(const std::string& name)
{
  for (const Service& service : services)
  {
    if (service.name == name)
    {
      return LaunchService(service);
    }
  }

  std::cerr << "[WDINITHOST] error: unknown srvc: " << name << '\n';
  return false;
}

int main()
{
  std::cout << "================================\n";
  std::cout << "========= WDINITHOST ===========\n";
  std::cout << "================================\n";

  std::cout << "[WDINITHOST] init..\n";

  if (!InitializeServices())
  {
    std::cerr << "[WDINITHOST] error: init fail or setup-requirement\n";
    return 1;
  }

  std::cout << "[WDINITHOST] srvc launched!\n";
  return 0;
}
