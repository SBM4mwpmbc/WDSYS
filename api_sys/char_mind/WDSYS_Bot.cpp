// this system is based on ImDaGoatCreates' Cyn_AI python project
// some bot stuff is trash af so i gotta come up with some new ahh stuff
#pragma message("Compile using the DLIB and VCPKG x64 win library with c++26")

// too many includes
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <tesseract/baseapi.h>
#include <leptonica/allheaders.h>
#include <random>
#include <filesystem>
#include <regex>
#include <string>
#include <chrono>
#include <ctime>
#include <opencv4/opencv2/objdetect.hpp>
#include <stdio.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <microphone_index.hpp>
#include <webcam_index.hpp>
#include <cstddef>
#include <cctype>
#include <stdexcept>
#include <whisper.h>
#include <format>
#include <opencv4/opencv2/dnn/dnn.hpp>
#include <algorithm>
#include <dlib/image_processing/frontal_face_detector.h>
#include <dlib/image_io.h>
#include <stdint.h>
#include <cstdio>
#include <httplib/httplib.h>
#include <optional>
#include "MoteusManager.h"
#include "face_render.h"
#include <initializer_list>
#include <iomanip>
#include <sstream>
#include <dlib/dnn.h>
#include <dlib/opencv.h>
#include <map>
#include <limits>
#include "YOLOManager.h"
#include <unordered_map>
#include <opencv4/opencv2/videoio.hpp>
#include <opencv4/opencv2/imgcodecs.hpp>
#include <opencv4/opencv2/imgproc.hpp>

YOLO::YOLOManager yolo_manager;

// some namespaces and some global vars

static std::string trim(const std::string& text);
std::string read_text_from_frame();
std::string describe_faces_in_frame();
std::string detect_obj_from_frame();
bool precise_wakeword_detected(const std::string& transcript);
std::string hybrid_recognize_speech();

using json = nlohmann::json;
namespace fs = std::filesystem;

const char* base_url = "localhost";
int port = 8900;

httplib::Client client(base_url, port);

const char* MICROPHONE_INDEX = "microphone_index.hpp";
const char* sr = "portaudio.h";

std::string MEMORY_FILE = "mrmy.json";
const char* whisper = "whisper.h";

cv::Mat frame;

static const std::string DIGEST_REG_PATH = "/WDSYS/system_wd/services/reg.dat";

struct DigestMoodEntry
{
  std::string mood;
  std::time_t expires;
};

std::vector<DigestMoodEntry> LoadDigestMoods();

std::string DigestMoodToFace(const std::string& mood)
{
  if (mood == "Satisfied")
  {
    return "default/happy";
  }

  if (mood == "Happy")
  {
    return "default/happy";
  }

  if (mood == "Refreshed")
  {
    return "default/neutral";
  }

  if (mood == "Hyper")
  {
    return "default/shocked";
  }

  if (mood == "Hyper-Intoxicated")
  {
    return "default/dizzy";
  }

  return "default/neutral";
}

std::string GetDigestFaceMood()
{
  const auto moods = LoadDigestMoods();

  if (moods.empty())
  {
    return "default/neutral";
  }

  // last active reg entry wins
  return DigestMoodToFace(moods.back().mood);
}

std::string current_timestamp()
{
  const auto now = std::chrono::system_clock::now();
  const std::time_t time_now = std::chrono::system_clock::to_time_t(now);

  std::tm local_time{};
#ifdef _WIN32
  localtime_s(&local_time, &time_now);
#else
  localtime_r(&time_now, &local_time);
#endif

  std::ostringstream timestamp;
  timestamp << std::put_time(&local_time, "%Y-%m-%d %H:%M:%S");

  return timestamp.str();
}

// whisper context params

whisper_context_params ctx_params = whisper_context_default_params();

whisper_context* ctx = whisper_init_from_file_with_params("/WDSYS/api_sys/char_mind/whisper/ggml-base.en.bin", ctx_params);

struct ParsedResponse
{
  std::string dialogue;
  std::vector<std::string> actions;
};

ParsedResponse ProcessResponse(const std::string& response);

std::optional<MotorAction> ParseMotorAction(const std::string& action)
{
  std::string normalized = action;

  std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char c)
  {
    return static_cast<char>(std::tolower(c));
  });

  normalized = trim(normalized);

  if (normalized.find("look both ways") != std::string::npos)
  {
    return MotorAction{MotorActionType::TurnHead, ActionVariant::LookBothWays};
  }

  if (normalized.find("side to side") != std::string::npos || normalized.find("turn head") != std::string::npos)
  {
    return MotorAction{MotorActionType::TurnHead, ActionVariant::SideToSide};
  }

  if (normalized.find("wave") != std::string::npos)
  {
    return MotorAction{MotorActionType::Wave};
  }

  if (normalized.find("bend down") != std::string::npos)
  {
    return MotorAction{MotorActionType::BendDown};
  }

  if (normalized.find("spin") != std::string::npos)
  {
    return MotorAction{MotorActionType::Spin};
  }

  if (normalized.find("turn body") != std::string::npos || normalized.find("turn around") != std::string::npos)
  {
    return MotorAction{MotorActionType::TurnBody};
  }

  if (normalized.find("walk") != std::string::npos)
  {
    return MotorAction{MotorActionType::Walk};
  }

  if (normalized.find("jog") != std::string::npos || normalized.find("run") != std::string::npos)
  {
    return MotorAction{MotorActionType::JogRun};
  }

  if (normalized.find("grab") != std::string::npos)
  {
    return MotorAction{MotorActionType::GrabObject};
  }

  return std::nullopt;
}

std::vector<MotorAction> ParseAllActions(const std::vector<std::string>& actions)
{
  std::vector<MotorAction> parsed_actions;

  for (const std::string& action : actions)
  {
    auto parsed = ParseMotorAction(action);

    if (parsed.has_value())
    {
      parsed_actions.push_back(parsed.value());
    }
    else
    {
      std::cerr << "[WDSYS BOT] error: unsupported action: " << action << '\n';
    }
  }

  return parsed_actions;
}

bool SubmitParsedActions(const ParsedResponse& parsed, MoteusManager& moteus_manager)
{
  // nothin to submit
  if (parsed.actions.empty())
  {
    return true;
  }

  // convert text actions into motoraction obj
  std::vector<MotorAction> motor_actions = ParseAllActions(parsed.actions);

  // reject entire batch if action was unsupported
  if (motor_actions.size() != parsed.actions.size())
  {
    std::cerr << "[WDSYS BOT] error: action-batch reject\n";
    return false;
  }

  // send validated actions to moteusmanager
  return moteus_manager.SubmitActions(motor_actions);
}

bool HandleBotResponse(const std::string& response, MoteusManager& moteus_manager)
{
  if (response.empty())
  {
    std::cerr << "[WDSYS BOT] error: AI-respn empty\n";
    return false;
  }

  ParsedResponse parsed;

  try
  {
    json response_json = json::parse(response);

    if (response_json.contains("dialogue") && response_json["dialogue"].is_string())
    {
      parsed.dialogue = response_json["dialogue"].get<std::string>();
    }

    if (response_json.contains("actions") && response_json["actions"].is_array())
    {
      for (const auto& action : response_json["actions"])
      {
	if (!action.is_string())
	{
	  std::cerr << "[WDSYS BOT] error: bad action-type\n";
	  return false;
	}

	parsed.actions.push_back(action.get<std::string>());
      }
    }
  }
  catch (const std::exception& e)
  {
    std::cerr << "[WDSYS BOT] error: AI-JSON prse-fail: " << e.what() << '\n';
    return false;
  }

  if (!parsed.dialogue.empty())
  {
    std::cout << "[WDSYS BOT] Dialogue: " << parsed.dialogue << '\n';
  }

  if (!parsed.actions.empty())
  {
    if (!SubmitParsedActions(parsed, moteus_manager))
    {
      std::cerr << "[WDSYS BPT] error: action-submiss fail\n";
      return false;
    }
  }

  return true;
}

void ReportMotorControllerStatus(const MoteusManager& manager)
{
  const auto controllers = manager.GetControllerStatus();

  if (controllers.empty())
  {
    std::cout << "[WDSYS BOT] no motor-controllers reg\n";
    return;
  }

  std::cout << "[WDSYS BOT] Motor controller status:\n";

  for (const auto& controller : controllers)
  {
    const char* communication_text = "UNKNOWN";

    switch (controller.communication_state)
    {
      case CommunicationState::NotChecked:
        communication_text = "NOT CHECKED";
        break;
      case CommunicationState::Pending:
        communication_text = "PENDING";
        break;
      case CommunicationState::Verified:
        communication_text = "VERIFIED";
        break;
      case CommunicationState::Failed:
        communication_text = "FAILED";
        break;
    }

    std::cout << "CAN ID: " << controller.can_id << " | Registered: " << (controller.registered ? "YES" : "NO") << " | Communication: " << communication_text << '\n';
  }
}

void RequestMotorControllerVerification(MoteusManager& manager)
{
  const auto controllers = manager.GetControllerStatus();

  if (controllers.empty())
  {
    std::cout << "[WDSYS BOT] No controllers avaialble for verification\n";
    return;
  }

  for (const auto& controller : controllers)
  {
    if (!controller.registered)
    {
      continue;
    }

    std::cout << "[WDSYS BOT] Requesting communication verification for CAN ID " << controller.can_id << "..\n";

    if (!manager.VerifyControllerCommunication(controller.can_id))
    {
      std::cerr << "[WDSYS BOT] error: submit-verification-request fail for CAN ID " << controller.can_id << '\n';
    }
  }
}

// load configs

json configread(void)
{
    std::ifstream file("config.json");

    if (!file.is_open())
    {
        throw std::runtime_error("[WDSYS BOT] error: config-load fail\n");
    }

    json CONFIG;
    file >> CONFIG;

    if (!CONFIG.is_object())
    {
      throw std::runtime_error("[WDSYS BOT] error: config-root not a JSON obj\n");
    }

    if (!CONFIG.contains("user_name") || !CONFIG["user_name"].is_string())
    {
      throw std::runtime_error("[WDSYS BOT] error: bad config-username\n");
    }

    return CONFIG;
}

// MASSIVE namespace
namespace dlib_face_model
{
  using namespace dlib;

  template <template <int, template<typename> class, int, typename> class block, int N, template<typename> class BN, typename SUBNET>
  using residual = add_prev1<block<N, BN, 1, tag1<SUBNET>>>;

  template <template <int, template<typename> class, int, typename> class block, int N, template<typename> class BN, typename SUBNET>
  using residual_down = add_prev2<avg_pool<2, 2, 2, 2, skip1<tag2<block<N, BN, 2, tag1<SUBNET>>>>>>;

  template <int N, template<typename> class BN, int stride, typename SUBNET>
  using block = BN<con<N, 3, 3, 1, 1, relu<BN<con<N, 3, 3, stride, stride, SUBNET>>>>>;

  template <int N, typename SUBNET>
  using ares = relu<residual<block, N, affine, SUBNET>>;

  template <int N, typename SUBNET>
  using ares_down = relu<residual_down<block, N, affine, SUBNET>>;

  template <typename SUBNET>
  using alevel0 = ares_down<256, SUBNET>;

  template <typename SUBNET>
  using alevel1 = ares<256, ares<256, ares_down<256, SUBNET>>>;

  template <typename SUBNET>
  using alevel2 = ares<128, ares<128, ares_down<128, SUBNET>>>;

  template <typename SUBNET>
  using alevel3 = ares<64, ares<64, ares<64, ares_down<64, SUBNET>>>>;

  template <typename SUBNET>
  using alevel4 = ares<32, ares<32, ares<32, SUBNET>>>;

  using anet_type = loss_metric<fc_no_bias<128, avg_pool_everything<alevel0<alevel1<alevel2<alevel3<alevel4<max_pool<3, 3, 2, 2, relu<affine<con<32, 7, 7, 2, 2, input_rgb_image_sized<150>>>>>>>>>>>>>;
}

// global var
std::vector<dlib::matrix<float, 0, 1>> known_face_encodings;
std::vector<dlib::matrix<float, 0, 1>> face_encodings;
std::vector<std::string> known_face_names;
std::string current_speaker = "Unknown";
std::vector<std::string> temp_memory_cache;
dlib::frontal_face_detector face_detector = dlib::get_frontal_face_detector();
dlib::shape_predictor shape_predictor;
dlib_face_model::anet_type face_rec_model;
bool face_models_initialized = false;

json config;

std::vector<std::string> WAKE_WORDS;
std::vector<std::string> WAKE_PREFIXES = {
    "", "ok ", "hay ", "hey "
};

std::string USER_NAME;

// initalize face models
bool initialize_face_models(const std::string& model_dir = "/WDSYS/api_sys/char_mind")
{
  const fs::path directory(model_dir);

  const auto landmark_path = directory / "shape_predictor_5_face_landmarks.dat";

  const auto resnet_path = directory / "dlib_face_recognition_resnet_model_v1.dat";

  if (!fs::is_regular_file(landmark_path) || !fs::is_regular_file(resnet_path))
  {
    std::cerr << "[WDSYS BOT] error: model-files missing\n";
    return false;
  }

  try
  {
    std::cout << "[WDSYS BOT] Loading landmark predictor.\n";

    dlib::deserialize(landmark_path.string()) >> shape_predictor;

    std::cout << "[WDSYS BOT] Loading ResNet model\n";
    dlib::deserialize(resnet_path.string()) >> face_rec_model;

    face_models_initialized = true;

    std::cout << "[WDSYS BOT] Both models loaded.\n";
    return true;
  }
  catch (const std::exception& e)
  {
    face_models_initialized = false;

    std::cerr << "[WDSYS FACE] error: model-load fail: " << e.what() << '\n';
    return false;
  }
}

// transcribe audio from the mic

std::string transcribe_audio(whisper_context* ctx, const std::vector<float>& audio_samples)
{
    if (ctx == nullptr || audio_samples.empty())
    {
        return "";
    }

    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);

    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = false;

    int result = whisper_full(ctx, params, audio_samples.data(), static_cast<int>(audio_samples.size()));

    if (result != 0)
    {
        return "";
    }

    std::string transcript;

    for (int i = 0; i < whisper_full_n_segments(ctx); ++i)
    {
        transcript += whisper_full_get_segment_text(ctx, i);
    }

    return transcript;
}

// load faces that are known

bool load_known_faces(const std::string& folder = "/WDSYS/gui/face/assets/facemodels")
{
  if (!face_models_initialized)
  {
    std::cerr << "[WDSYS BOT] error: face-models noinit\n";
    return false;
  }

  if (!fs::exists(folder))
  {
    fs::create_directories(folder);
    std::cout << "[WDSYS BOT] created face dir: " << folder << '\n';
    return true;
  }

  known_face_encodings.clear();
  known_face_names.clear();

  for (const auto& entry : fs::directory_iterator(folder))
  {
    if (!entry.is_regular_file())
    {
      continue;
    }

    // turn img extensions to lowercase

    std::string extension = entry.path().extension().string();

    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
	return static_cast<char>(std::tolower(c));
    });

    if (extension != ".jpg" && extension != ".jpeg" && extension != ".png")
    {
      std::cerr << "[WDSYS BOT] face must be jpg, jpeg, or png!\n";
      return false;
    }

    const std::string name = entry.path().stem().string();

    try
    {
      cv::Mat image = cv::imread(entry.path().string());

      if (image.empty())
      {
	std::cerr << "[WDSYS BOT] error: load fail: " << entry.path() << '\n';
      }

	cv::Mat rgb_image;
	cv::cvtColor(image, rgb_image, cv::COLOR_BGR2RGB);

	dlib::cv_image<dlib::rgb_pixel> dlib_image(rgb_image);

	const auto faces = face_detector(dlib_image);

	if (faces.empty())
	{
	  std::cerr << "[WDSYS BOT] error: no-face: " << name << '\n';
	  return false;
	}

	// select largest detected face
	const auto largest_face = *std::max_element(faces.begin(), faces.end(), [](const dlib::rectangle& a, const dlib::rectangle& b) {
	    return a.area() < b.area();
	});

	dlib::full_object_detection landmarks = shape_predictor(dlib_image, largest_face);

	dlib::matrix<dlib::rgb_pixel> face_chip;

	dlib::extract_image_chip(dlib_image, dlib::get_face_chip_details(landmarks, 150, 0.25), face_chip);

	std::vector<dlib::matrix<dlib::rgb_pixel>> face_chips;
	face_chips.push_back(face_chip);

	const auto descriptors = face_rec_model(face_chips);

	if (descriptors.empty())
	{
	  std::cerr << "[WDSYS BOT] error: face descriptors empty\n";
	  return false;
	}

	known_face_encodings.push_back(descriptors[0]);
	known_face_names.push_back(name);

	std::cout << "[WDSYS BOT] Loaded known face: " << name << '\n';
      }
      catch (const std::exception& e)
      {
	std::cerr << "[WDSYS BOT] error loading face: " << name << ": " << e.what() << '\n';
	return false;
      }
    }

    std::cout << "[WDSYS BOT] Loaded known face(s) " << known_face_encodings.size() << '\n';
    return true;
}

// recognize hybrid speech
std::vector<float> capture_audio(int device_index, double phrase_time_limit);
std::string recognize_google_local(const std::vector<float>& audio_samples);
std::string normalize_text(const std::string& text);
std::string merge_transcripts(const std::string& whisper_text, const std::string& google_text);

std::string hybrid_recognize_speech()
{
    std::vector<float> audio = capture_audio(0, 10.0);

    if (audio.empty())
    {
        return "";
    }

    std::string whisper_text = transcribe_audio(ctx, audio);
    std::string google_text = recognize_google_local(audio);

    return merge_transcripts(whisper_text, google_text);
}

// memory func

json load_memory(void)
{
    if (!fs::exists(MEMORY_FILE))
    {
        return json::array();
    }

    std::ifstream file(MEMORY_FILE);

    if (!file.is_open())
    {
        return json::array();
    }

    try
    {
        json memory;
        file >> memory;

        return memory.is_array() ? memory : json::array();
    }
    catch (const std::exception& e)
    {
        return json::array();
    }
    
}

// trim helper

static std::string trim(const std::string& input)
{
    const size_t start = input.find_first_not_of(" \t\n\r");

    if (start == std::string::npos)
    {
        return "";
    }

    const size_t end = input.find_last_not_of(" \t\n\r");
    
    return input.substr(start, end - start + 1);
}

// auto update memory, dunno if it should have a wait command or some crap like that

void auto_update_memory(const char* user_input, const char* ai_reply)
{
    json memory = load_memory();
    // some ugly stuff going on here! E

    std::string cleaned_user_input = user_input ? trim(user_input) : "";
    std::string cleaned_ai_reply = ai_reply ? trim(ai_reply) : "";

    auto entry_exists = [](const json& data, const std::string& role, const std::string& content) -> bool
    {
        for (const auto& entry : data)
        {
            if (entry.is_object() && entry.value("role", "") == role && entry.value("content", "") == content)
            {
                return true;
            }
        }

        return false;
    };

    if (cleaned_user_input.size() > 5 && cleaned_user_input.size() < 300 && !entry_exists(memory, "user", cleaned_user_input))
    {
      memory.push_back({{"role", "user"}, {"content", cleaned_user_input}, {"time", current_timestamp()}});

        temp_memory_cache.push_back(cleaned_user_input);
    }
    
    if (cleaned_ai_reply.size() > 5 && cleaned_ai_reply.size() < 300 && !entry_exists(memory, "ai", cleaned_ai_reply))
    {
        memory.push_back({{"role", "ai"}, {"content", cleaned_ai_reply}, {"time", current_timestamp()}});

        temp_memory_cache.push_back(cleaned_ai_reply);
    }

    std::ofstream file(MEMORY_FILE);

    if (!file.is_open())
    {
        throw std::runtime_error("MEMORY SAVE ERR");
    }

    file << memory.dump(4);
}

// self explanatory

json load_system_prompt(const std::string& file_path = "personality.json")
{
    try
    {
        std::ifstream file(file_path);

        if (!file.is_open())
        {
            throw std::runtime_error("personality.json could not be loaded.\n");
        }

	json personality;
	file >> personality;

	return personality;

    }
    catch (const std::exception& e)
    {
      return json("");
    }
}

std::string ExtractDialogue(const std::string& response)
{
  std::string dialogue;
  bool inside_action = false;

  for (char c : response)
  {
    if (c == '*')
    {
      inside_action = !inside_action;
      continue;
    }

    if (!inside_action)
    {
      dialogue += c;
    }
  }

  return trim(dialogue);
}

std::vector<std::string> ExtractActions(const std::string& response)
{
  std::vector<std::string> actions;

  bool inside_action = false;
  std::string current_action;

  for (char c : response)
  {
    if (c == '*')
    {
      if (inside_action)
      {
	std::string action = trim(current_action);

	if (!action.empty())
	{
	  actions.push_back(action);
	}

	current_action.clear();
	inside_action = false;
      }
      else
      {
	inside_action = true;
      }

      continue;
    }

    if (inside_action)
    {
      current_action += c;
    }
  }

  return actions;
}

ParsedResponse ProcessResponse(const std::string& response)
{
  ParsedResponse parsed;
  parsed.dialogue = ExtractDialogue(response);
  parsed.actions = ExtractActions(response);

  return parsed;
}

std::string get_chat_response(const char* user_input, const std::string& file_path = "personality.json")
{
    json system_prompt_content = load_system_prompt(file_path);

    if (user_input == nullptr || user_input[0] == '\0')
    {
      return "";
    }

    json data = {
        {"model", "WDSYS_BotModel"},
        {"messages", json::array({
            {
                {"role", "system"},
                {"content", system_prompt_content}
            },
            {
                {"role", "user"},
                {"content", user_input}
            }
        })}
    };

    auto res = client.Post("/api/generate", data.dump(), "application/json");

    if (!res)
    {
      std::cerr << "[WDSYS BOT] error: locahostcnnct fail\n";
      return "";
    }

    if (res->status != 200)
    {
      std::cerr << "[WDSYS BOT] error: HTTP " << res->status << '\n';
      return "";
    }

    try
    {
      json response_json = json::parse(res->body);
      return response_json["choices"][0]["message"]["content"].get<std::string>();
    }
    catch (const std::exception& e)
    {
      std::cerr << "[WDSYS BOT] error: bad-respn: " << e.what() << '\n';
      return "";
    }
}

cv::Mat capture_webcam_frame()
{
    cv::VideoCapture cap(1, cv::CAP_V4L2);
    for (int i = 0; i < 35; i++)
    {
        bool ret = cap.read(frame);
        if (ret)
        {
            return frame;
        }
    }
    cap.release();
    return frame;
}

std::string image_to_text()
{
    tesseract::TessBaseAPI tessapi;

    if (tessapi.Init(nullptr, "eng") != 0)
    {
        throw std::runtime_error("TESSEACT IMAGE_TO_TEXT INIT ERR");
    }

    tessapi.SetPageSegMode(tesseract::PSM_SINGLE_BLOCK);

    tessapi.SetImage(frame.data, frame.cols, frame.rows, frame.channels(), static_cast<int>(frame.step));
    char* result = tessapi.GetUTF8Text();

    std::string text = result ? result : "";

    delete[] result;
    tessapi.End();

    return text;
}

std::string read_text_from_frame()
{
    if (frame.empty())
    {
        return "";
    }

    return image_to_text();
}

std::string detect_obj_from_frame()
{
  if (frame.empty())
  {
    return "OBJ DETECT NULL";
  }

  if (!yolo_manager.IsInitialized())
  {
    return "OBJ DETECT NULL";
  }

  const std::vector<YOLO::Detection> detections = yolo_manager.Detect(frame);

  if (detections.empty())
  {
    return "I don't see anything in my good ol' vision!";
  }

  std::unordered_map<std::string, int> summary;

  for (const auto& detection : detections)
  {
    if (detection.label.empty())
    {
      continue;
    }

    summary[detection.label]++;
  }

  if (summary.empty())
  {
    return "OBJ DETECT NULL";
  }

  std::string result;

  for (const auto& [label, count] : summary)
  {
    if (!result.empty())
    {
      result += ", ";
    }

    result += std::to_string(count) + " ";
    result += (count == 1) ? label : label + "s";
  }

  return result;
}

std::string describe_faces_in_frame()
{
  if (frame.empty())
  {
    return "I can't see anything.";
  }

  if (!face_models_initialized)
  {
    return "Face recognition is unavailable";
  }

  if (known_face_encodings.size() != known_face_names.size())
  {
    return "Known face database is invalid";
  }

  current_speaker = "Unknown";

  try
  {
    cv::Mat rgb_frame;
    cv::cvtColor(frame, rgb_frame, cv::COLOR_BGR2RGB);

    dlib::cv_image<dlib::rgb_pixel> dlib_frame(rgb_frame);

    // detect faces
    const auto detections = face_detector(dlib_frame);

    if (detections.empty())
    {
      return "No faces detected";
    }

    // extract facial chips shithead!
    std::vector<dlib::matrix<dlib::rgb_pixel>> face_chips;
    face_chips.reserve(detections.size());

    for (const auto& detection : detections)
    {
      auto landmarks = shape_predictor(dlib_frame, detection);

      dlib::matrix<dlib::rgb_pixel> face_chip;

      dlib::extract_image_chip(dlib_frame, dlib::get_face_chip_details(landmarks, 150, 0.25), face_chip);

      face_chips.push_back(std::move(face_chip));
    }

    // generate descriptors for all detected faces
    const auto detected_encodings = face_rec_model(face_chips);

    if (detected_encodings.empty())
    {
      return "No face descriptors generated";
    }

    std::map<std::string, std::size_t> summary;

    // match each detected face against encoding database
    for (const auto& encoding : detected_encodings)
    {
      double best_distance = std::numeric_limits<double>::max();
      std::size_t best_index = 0;
      bool matched = false;

      for (std::size_t i = 0; i < known_face_encodings.size(); ++i)
      {
	const double distance = dlib::length(known_face_encodings[i] - encoding);
	if (distance < best_distance)
	{
	  best_distance = distance;
	  best_index = i;
	}
      }

      if (!known_face_encodings.empty() && best_distance <= 0.45)
      {
	matched = true;
      }

      if (matched)
      {
	const std::string& name = known_face_names[best_index];

	++summary[name];

	if (name == USER_NAME)
	{
	  current_speaker = USER_NAME;
	}
      }
      else
      {
	++summary["Unknown"];
      }
    }

    // build final desc
    std::string result = "I see ";
    bool first = true;

    for (const auto& [name, count] : summary)
    {
      if (!first)
      {
	result += ", ";
      }

      if (count > 1)
      {
	result += std::to_string(count) + " ";
      }

      result += name;
      first = false;
    }

    return result + ".";
  }
  catch (const std::exception& e)
  {
    std::cerr << "[WDSYS BOT] error: face_recog fail: " << e.what() << '\n';
    return "Face recognition encountered an error.";
  }
}

const char* recognize_face_greeting()
{
  frame = capture_webcam_frame();

  if (frame.empty())
  {
    return "[WDSYS BOT] error: frame empty";
  }

  if (!face_models_initialized)
  {
    return "[WDSYS BOT] error: face model fail";
  }

  if (known_face_encodings.size() != known_face_names.size())
  {
    return "[WDSYS BOT] error: face-database fail";
  }

  current_speaker = "Unknown";

  try
  {
    cv::Mat rgb_frame;
    cv::cvtColor(frame, rgb_frame, cv::COLOR_BGR2RGB);

    dlib::cv_image<dlib::rgb_pixel> dlib_frame(rgb_frame);

    // detect faces in cam frame
    const auto face_rectangles = face_detector(dlib_frame);

    if (face_rectangles.empty())
    {
      return "I don't see anyone in particular.";
    }

    // generate normalized face chips
    std::vector<dlib::matrix<dlib::rgb_pixel>> face_chips;
    face_chips.reserve(face_rectangles.size());

    for (const auto& face : face_rectangles)
    {
      auto shape = shape_predictor(dlib_frame, face);

      dlib::matrix<dlib::rgb_pixel> face_chip;

      dlib::extract_image_chip(dlib_frame, dlib::get_face_chip_details(shape, 150, 0.25), face_chip);

      face_chips.push_back(std::move(face_chip));
    }

    // generate face desc
    const auto face_encodings = face_rec_model(face_chips);

    if (face_encodings.empty())
    {
      return "I don't see anyone in particular.";
    }

    // find closest registered face
    double best_distance = std::numeric_limits<double>::max();
    std::size_t best_index = 0;
    bool matched = false;

    for (const auto& face_encoding : face_encodings)
    {
      for (std::size_t i = 0; i < known_face_encodings.size(); ++i)
      {
	const double distance = dlib::length(known_face_encodings[i] - face_encoding);

	if (distance < best_distance)
	{
	  best_distance = distance;
	  best_index = i;
	}
      }
    }

    if (!known_face_encodings.empty() && best_distance <= 0.45)
    {
      matched = true;
    }

    if (matched)
    {
      current_speaker = known_face_names[best_index];

      if (current_speaker == USER_NAME)
      {
	return "Hey! Good to see you again!";
      }

      return "Hello there, or something.";
    }

    return "Who are you.. exactly?";
  }
  catch (const std::exception& e)
  {
    std::cerr << "[WDSYS BOT] error: greeting fail: " << e.what() << '\n';
    return "FACE RECOG ERROR";
  }
}

std::vector<DigestMoodEntry> LoadDigestMoods()
{
  std::vector<DigestMoodEntry> moods;

  std::ifstream file(DIGEST_REG_PATH);

  if (!file.is_open())
  {
    std::cerr << "[WDSYS BOT] error: digest-reg unavail\n";
    return moods;
  }

  std::string line;
  bool in_mood_block = false;
  DigestMoodEntry current{};

  while (std::getline(file, line))
  {
    if (line.find("[ \"DIGEST MOOD - ") != std::string::npos)
    {
      in_mood_block = true;
      current = {};
      continue;
    }

    if (!in_mood_block)
    {
      continue;
    }

    if (line.find("VALUEDATA=") != std::string::npos)
    {
      std::size_t start = line.find('"', line.find("VALUEDATA="));

      if (start != std::string::npos)
      {
	++start;
	std::size_t end = line.find('"', start);

	if (end != std::string::npos)
	{
	  current.mood = line.substr(start, end - start);
	}
      }
    }

    if (line.find("EXPIRES=") != std::string::npos)
    {
      std::size_t start = line.find("EXPIRES=");
      start += 8;

      std::size_t end = line.find(':', start);
      std::string value = line.substr(start, end - start);

      try
      {
	current.expires = static_cast<std::time_t>(std::stoll(value));
      }
      catch (...)
      {
	current.expires = 0;
      }
    }

    if (line.find(":APPLY:") != std::string::npos)
    {
      if (!current.mood.empty() && current.expires > std::time(nullptr))
      {
	moods.push_back(current);
      }

      in_mood_block = false;
    }
  }

  return moods;
}
  
double similarity_ratio(const std::string& a, const std::string& b)
{
  if (a.empty() && b.empty())
  {
    return 1.0;
  }

  const size_t m = a.size();
  const size_t n = b.size();

  std::vector<size_t> previous(n + 1);
  std::vector<size_t> current(n + 1);

  for (size_t j = 0; j <= n; ++j)
  {
    previous[j] = j;
  }

  for (size_t i = 1; i <= m; ++i)
  {
    current[0] = i;

    for (size_t j = 1; j <= n; ++j)
    {
      size_t cost = (a[i - 1] == b[j - 1]) ? 0 : 1;

      current[j] = std::min({previous[j] + 1, current[j - 1] + 1, previous[j - 1] + cost});
    }

    previous.swap(current);
  }

  size_t distance = previous[n];

  return 1.0 - static_cast<double>(distance) / std::max(m, n);
}

bool precise_wakeword_detected(const std::string& transcript)
{
  auto normalize = [](std::string value)
  {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });

    const auto start = value.find_first_not_of(" \t\n\r");

    if (start == std::string::npos)
    {
      return std::string{};
    }

    const auto end = value.find_last_not_of(" \t\n\r");
    value = value.substr(start, end - start + 1);

    value.erase(std::remove_if(value.begin(), value.end(), [](unsigned char c) {
      return std::ispunct(c);
    }), value.end());

    return value;
  };

  const std::string normalized_text = normalize(transcript);

  if (normalized_text.empty())
  {
    return false;
  }

  for (const auto& prefix : WAKE_PREFIXES)
  {
    for (const auto& word : WAKE_WORDS)
    {
      const std::string phrase = normalize(prefix + word);

      if (phrase.empty())
      {
	continue;
      }

      if (normalized_text == phrase || similarity_ratio(normalized_text, phrase) > 0.85)
      {
	return true;
      }
    }
  }

  return false;
}

bool check_for_depart(const std::string& user_text)
{
  static const std::vector<std::string> farewell_phrases =
  {
    "bye",
    "see you",
    "cya",
    "see ya",
    "goodbye",
    "Bye",
    "See you",
    "Cya",
    "See ya",
    "Goodbye"
  };

  for (const auto& phrase : farewell_phrases)
  {
    if (user_text == phrase || user_text.find(phrase) != std::string::npos)
    {
      return true;
    }
  }

  return false;
}

int BTMN(MoteusManager& moteus_manager)
{
  static bool in_conversation = false;

  if (!in_conversation)
  {
    while (!in_conversation)
    {
      std::string wake_text = hybrid_recognize_speech();

      if (!wake_text.empty() && precise_wakeword_detected(wake_text))
      {
	in_conversation = true;

	FaceRender::DisplayMood(GetDigestFaceMood());
	
	if (current_speaker == "Unknown")
	{
	  current_speaker = USER_NAME;
	}

	std::cout << recognize_face_greeting() << '\n';
      }

    }

    return 0;
  }


    std::string user_input = hybrid_recognize_speech();

    if (user_input.empty())
    {
      return 0;
    }

    std::string user_text_lower = user_input;

    std::transform(user_text_lower.begin(), user_text_lower.end(), user_text_lower.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });

    if (check_for_depart(user_text_lower))
    {
	  cv::Mat frame = capture_webcam_frame();
	  // do NOT do the read text, as it'll be embarrasing..
	  
      in_conversation = false;
      current_speaker = "Unknown";
      return 0;
    } // below, i still dont know if it applies to actual mind, but who cares
    else if (user_text_lower == "what time is it" || user_text_lower == "whats the time" || user_text_lower == "what is the time right now") // or hell
	{
	  std::string current_time = current_timestamp();

	  json response = {
	    {"dialogue", "It is currently " + current_time}
	  };

	  std::cout << response.dump(2) << '\n';
	  std::string response_text = response.dump();
	  auto_update_memory(user_input.c_str(), response_text.c_str());
	  return 0;
	}
	else if (user_text_lower == "what does this say" || user_text_lower == "read this" || user_text_lower == "can you read this please" || user_text_lower == "can you read this")
        {
	  frame = capture_webcam_frame();
	  std::string text = trim(read_text_from_frame());

	  json response;
	  
	  if (!text.empty())
	  {
	    response = {
	      {"dialogue", "It says " + text}
	    };
	  }
	  else
	  {
	    response = {
	      {"dialogue", "There's no text there? Jeez, I hate pranks like this.."}
	    };
	  }

	  std::string response_text = response.dump();

	  auto_update_memory(user_input.c_str(), response_text.c_str());
	  return 0;
	}
	else if (user_text_lower == "who do you see" || user_text_lower == "whos there" || user_text_lower == "who is there" || user_text_lower == "is there anyone there" || user_text_lower == "anyone there")
	{
	  frame = capture_webcam_frame();
	  std::string faces_desc = describe_faces_in_frame();

	  json response = {
	    {"dialogue", faces_desc.empty() ? "I can't identify anyone, genius." : faces_desc}
	  };

	  std::string response_text = response.dump(); // wait brb response is taking a massive fucking dump

	  std::cout << response_text << '\n';

	  auto_update_memory(user_input.c_str(), response_text.c_str());

	  return 0;
	}
	else if (user_text_lower == "objects" || user_text_lower == "look" || user_text_lower == "look there" || user_text_lower == "look over there")
	{
	  frame = capture_webcam_frame();
	  std::string faces_description = describe_faces_in_frame();
	  std::string obj_desc = detect_obj_from_frame();

	  std::string dialogue1 = faces_description.empty() ? "I don't see.. anyone?" : faces_description;
	  std::string dialogue2 = std::string(" I also see ") + (obj_desc.empty() ? "nothing unusual." : obj_desc);
	  std::string dialogue = dialogue1 + dialogue2;

          json response = {
	    {"dialogue", dialogue}
	  };

	  std::string response_text = response.dump();

	  std::cout << response_text << '\n';
	  
	  auto_update_memory(user_input.c_str(), response_text.c_str());
	  return 0;
	}
	else
	{
	  frame = capture_webcam_frame();
	  std::string response = get_chat_response(user_input.c_str());

	  if (response.empty())
	  {
	    std::cerr << "[WDSYS BOT] error: AI respn empty\n";
	    return 1;
	  }

	  json parsed_response;

	  try
	  {
	    parsed_response = json::parse(response);
	  }
	  catch (const json::parse_error& e)
	  {
	    std::cerr << "[WDSYS BOT] error: bad JSON respn: " << e.what() << '\n';
	    return 1;
	  }

	  if (!parsed_response.is_object())
	  {
	    std::cerr << "[WDSYS BOT] error: AI respn not JSON-obj\n";
	    return 1;
	  }

	  if (!parsed_response.contains("dialogue") || !parsed_response["dialogue"].is_string())
	  {
	    std::cerr << "[WDSYS BOT] error: missing or bad dialogue-field\n";
	    return 1;
	  }

	  if (parsed_response.contains("actions") && !parsed_response["actions"].is_array())
	  {
	    std::cerr << "[WDSYS BOT] error: actions not array\n";
	    return 1;
	  }

	  if (!HandleBotResponse(response, moteus_manager))
	  {
	    std::cerr << "[WDSYS BOT] error: AIrespn handle fail\n";
	    return 1;
	  }

	  std::string response_text = parsed_response.dump();

	  auto_update_memory(user_input.c_str(), parsed_response["dialogue"].get<std::string>().c_str());

	  return 0;
	}
}

int main(void)
{
  try
  {
    config = configread();

    WAKE_WORDS = config.value("wake_words", std::vector<std::string>{});

    WAKE_PREFIXES = config.value("wake_prefixes", std::vector<std::string>{"", "ok", "hay ", "hey "});

    USER_NAME = config.at("user_name").get<std::string>();
  }
  catch (const std::exception& e)
  {
    std::cerr << "[WDSYS BOT] error: config: " << e.what() << '\n';
    return 1;
  }

  if (!yolo_manager.Initialize("/WDSYS/api_sys/char_mind/yolov5n.onnx"))
  {
    std::cerr << "[WDSYS BOT] error: yolo-init fail\n";
  }

  if (!initialize_face_models())
  {
    std::cerr << "[WDSYS BOT] Face recog unavail\n";
  }
  else
  {
    load_known_faces();
  }
  MoteusManager moteus_manager;

  if (!moteus_manager.Initialize())
  {
    std::cerr << "[WDSYS BOT] error: moteus-init fail\n";
    return 1;
  }

  ReportMotorControllerStatus(moteus_manager);
  RequestMotorControllerVerification(moteus_manager);
  
  bool loop = true;

  while (loop)
  {
    if (BTMN(moteus_manager) != 0)
    {
      std::cerr << "[WDSYS BOT] error: BTMN-cycle fail\n";
      break;
    }
  }

  moteus_manager.Shutdown();
  return 0;
}
