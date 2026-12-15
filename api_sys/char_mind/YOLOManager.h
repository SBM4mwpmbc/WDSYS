#include <opencv4/opencv2/core.hpp>
#include <opencv4/opencv2/dnn.hpp>

#include <string>
#include <vector>

namespace YOLO
{
  struct Detection
  {
    std::string label;
    float confidence = 0.0f;

    int class_id = -1;
    cv::Rect bounding_box;
  };
  
  class YOLOManager
  {
  public:
    bool Initialize(const std::string& model_path);

    std::vector<Detection> Detect(const cv::Mat& frame, float confidence_threshold = 0.45f);
    bool IsInitialized() const;

  private:
    cv::dnn::Net network;
    bool initialized = false;
  };
}