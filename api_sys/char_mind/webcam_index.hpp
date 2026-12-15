#ifndef WEBCAM_INDEX_HPP
#define WEBCAM_INDEX_HPP

#include <cstdio>
#include <stdio.h>
#include <string>
#include <opencv2/opencv.hpp>

inline int test_camera_until_valid_frame(int indexx = 1, int target_frame = 35, int max_frames = 36)
{
  printf("[WEBCAM_INDEX] CAMOPEN at index %d..\n", indexx);

  cv::VideoCapture cap(indexx);

  if (!cap.isOpened())
  {
    printf("[WEBCAM_INDEX] error: open-cam error, index %d\n", indexx);
    return 1;
  }
  
  cv::Mat valid_frame;
  int frame_count = 0;

  printf("[WEBCAM_INDEX] CAPTURE TO: %d FRAMES::FIND VALID\n", max_frames);

  while (frame_count < max_frames)
  {
    cv::Mat frame;
    const bool ret = cap.read(frame);
    ++frame_count;

    if (!ret || frame.empty())
    {
      printf("[WEBCAM_INDEX] error: frame %d capture\n", frame_count);
      continue;
    }

    printf("[WEBCAM_INDEX] Frame %d captured\n", frame_count);

    if (frame_count == target_frame)
    {
      valid_frame = frame.clone();
      break;
    }
  }

  cap.release();

  if (!valid_frame.empty())
  {
    printf("[WEBCAM_INDEX] Valid frame %d captured (%dx%d)\n", target_frame, valid_frame.cols, valid_frame.rows);
  }
  else
  {
    printf("[WEBCAM_INDEX] VLD FRAME NULL AT/BEFORE FRAME %d\n", max_frames);
    return 1;
  }

  return 0;
}

#endif