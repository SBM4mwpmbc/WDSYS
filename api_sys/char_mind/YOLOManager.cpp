#include "YOLOManager.h"
#include <opencv4/opencv2/imgproc.hpp>
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

namespace YOLO
{
  namespace
  {
    constexpr int INPUT_WIDTH = 640;
    constexpr int INPUT_HEIGHT = 640;
    constexpr int CLASS_COUNT = 80;

    const std::array<const char*, CLASS_COUNT> CLASS_NAMES =
    {
      "person", "bicycle", "car", "motorcycle", "airplane",
      "bus", "train", "truck", "boat", "traffic light",
      "fire hydrant", "stop sign", "parking meter", "bench",
      "bird", "cat", "dog", "horse", "sheep", "cow",
      "elephant", "bear", "zebra", "giraffe", "backpack",
      "umbrella", "handbag", "tie", "suitcase", "frisbee",
      "skis", "snowboard", "sports ball", "kite",
      "baseball bat", "baseball glove", "skateboard",
      "surfboard", "tennis racket", "bottle", "wine glass",
      "cup", "fork", "knife", "spoon", "bowl", "banana",
      "apple", "sandwich", "orange", "broccoli", "carrot",
      "hot dog", "pizza", "donut", "cake", "chair", "couch",
      "potted plant", "bed", "dining table", "toilet", "tv",
      "laptop", "mouse", "remote", "keyboard", "cell phone",
      "microwave", "oven", "toaster", "sink", "refrigerator",
      "book", "clock", "vase", "scissors", "teddy bear",
      "hair drier", "toothbrush"
    };
  }

  bool YOLOManager::Initialize(const std::string& model_path)
  {
    try
    {
      network = cv::dnn::readNetFromONNX(model_path);

      if (network.empty())
      {
	std::cerr << "[YOLO] error: empty model\n";
	initialized = false;
	return false;
      }

      network.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
      network.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);

      initialized = true;

      std::cout << "[YOLO] Model init success.\n";
      return true;
    }
    catch (const cv::Exception& e)
    {
      std::cerr << "[YOLO] model-init fail: " << e.what() << '\n';
      initialized = false;
      return false;
    }
  }

  std::vector<Detection> YOLOManager::Detect(const cv::Mat& frame, float confidence_threshold)
  {
    std::vector<Detection> detections;

    if (!initialized || frame.empty())
    {
      return detections;
    }

    cv::Mat resized;
    cv::resize(frame, resized, cv::Size(INPUT_WIDTH, INPUT_HEIGHT));

    cv::Mat blob = cv::dnn::blobFromImage(resized, 1.0 / 255.0, cv::Size(INPUT_WIDTH, INPUT_HEIGHT), cv::Scalar(), true, false);

    network.setInput(blob);

    std::vector<cv::Mat> outputs;
    network.forward(outputs, network.getUnconnectedOutLayersNames());

    if (outputs.empty())
    {
      return detections;
    }

    const cv::Mat& output = outputs[0];

    if (output.dims != 3 || output.size[2] != CLASS_COUNT + 5)
    {
      std::cerr << "[YOLO] error: unexpected output-tensor shape\n";
      return detections;
    }

    const int candidate_count = output.size[1];

    cv::Mat predictions(candidate_count, CLASS_COUNT + 5, CV_32F, const_cast<float*>(output.ptr<float>()));

    std::vector<cv::Rect> boxes;
    std::vector<float> scores;
    std::vector<int> class_ids;

    const float scale_x = static_cast<float>(frame.cols) / INPUT_WIDTH;
    const float scale_y = static_cast<float>(frame.rows) / INPUT_HEIGHT;

    for (int i = 0; i < candidate_count; ++i)
    {
      const float* row = predictions.ptr<float>(i);

      const float objectness = row[4];

      if (objectness <= 0.0f)
      {
	continue;
      }

      cv::Mat class_scores(1, CLASS_COUNT, CV_32F, const_cast<float*>(row + 5));

      cv::Point class_id_point;
      double class_source;

      cv::minMaxLoc(class_scores, nullptr, &class_source, nullptr, &class_id_point);

      const float confidence = objectness * static_cast<float>(class_score);

      if (confidence < confidence_threshold)
      {
	continue;
      }

      const float center_x = row[0] * scale_x;
      const float center_y = row[1] * scale_y;
      const float width = row[2] * scale_x;
      const float height = row[3] * scale_y;

      const int left = static_cast<int>(center_x - width / 2.0f);
      const int top = static_cast<int>(center_y - height / 2.0f);

      cv::Rect box(left, top, static_cast<int>(width), static_cast<int>(height));

      box &= cv::Rect(0, 0, frame.cols, frame.rows);

      if (box.empty())
      {
	continue;
      }

      boxes.push_back(box);
      scores.push_back(confidence);
      class_ids.push_back(class_id_point.x);
    }

    std::vector<int> selected;

    cv::dnn::NMSBoxes(boxes, scores, confidence_threshold, 0.45f, selected);

    for (int index : selected)
    {
      const int clas_id = class_ids[index];

      detections.push_back({CLASS_NAMES[class_id], scores[index], class_id, boxes[index]});
    }

    return detections;
  }

  bool YOLOManager::IsInitialized() const
  {
    return initialized;
  }
}
