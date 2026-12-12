#include "face_render.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm_fourcc.h>

#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <cstdint>
#include <cstring>

#include <iostream>
#include <string>
#include <unordered_map>

namespace FaceRender
{
  namespace
  {

    struct FaceAsset
    {
      std::string image_path;
      std::string audio_path;
    };
    
    const std::unordered_map<std::string, FaceAsset> face_assets = {
      // default expr
      {"default/angry", {"/WDSYS/gui/face/assets/default/angry.png", ""}},
      {"default/annoyed", {"/WDSYS/gui/face/assets/default/annoyed.png", ""}},
      {"default/confused", {"/WDSYS/gui/face/assets/default/confused.png", ""}},
      {"default/dizzy", {"/WDSYS/gui/face/assets/default/dizzy.png", ""}},
      {"default/embarrassed", {"/WDSYS/gui/face/assets/default/embarrassed.png", ""}},
      {"default/furious", {"/WDSYS/gui/face/assets/default/furious.png", ""}},
      {"default/happy", {"/WDSYS/gui/face/assets/default/happy.png", ""}},
      {"default/neutral", {"/WDSYS/gui/face/assets/default/neutral.png", ""}},
      {"default/sad", {"/WDSYS/gui/face/assets/default/sad.png", ""}},
      {"default/scared", {"/WDSYS/gui/face/assets/default/scared.png", ""}},
      {"default/shocked", {"/WDSYS/gui/face/assets/default/shocked.png", ""}},
      {"default/terrified", {"/WDSYS/gui/face/assets/default/terrified.png", ""}},
      {"default/worried", {"/WDSYS/gui/face/assets/default/worried.png", ""}},

      // special expr
      {"special/manface", { "/WDSYS/gui/face/assets/special/manface.png", "/WDSYS/gui/face/assets/special/smg34_bootlegmusic.wav" }},
      {"special/moneymouth", { "/WDSYS/gui/face/assets/special/moneymouth.png", "/WDSYS/gui/face/assets/special/money_jackpot.wav" }},
      {"special/screenshotted", { "/WDSYS/gui/face/assets/special/screenshotted.png", "/WDSYS/gui/face/assets/special/what.wav" }},
      {"special/screenshottedalt", { "/WDSYS/gui/face/assets/special/screenshottedalt.png", "" }},

      // sys expr
      {"system/buffering", {"/WDSYS/gui/face/assets/system/buffering.png", ""}},
      {"system/error606", {"/WDSYS/gui/face/assets/system/error606.png", ""}},
      {"system/fatalerror", {"/WDSYS/gui/face/assets/system/fatalerror.png", ""}},
      {"system/rebooting", {"/WDSYS/gui/face/assets/system/rebooting.png", ""}},
      {"system/sleep", {"/WDSYS/gui/face/assets/system/sleep.png", ""}},
      {"system/systemstandby", {"/WDSYS/gui/face/assets/system/systemstandby.png", ""}}
    };

    struct AudioEngine
    {
      ma_engine engine;
      bool initialized = false;

      AudioEngine()
      {
	initialized = ma_engine_init(NULL, &engine) == MA_SUCCESS;

	if (!initialized)
	{
	  std::cerr << "[WDSYS FACE] error: audio-init fail\n";
	}
      }

      ~AudioEngine()
      {
	if (initialized)
	{
	  ma_engine_uninit(&engine);
	}
      }
    };

    AudioEngine& GetAudioEngine()
    {
      static AudioEngine audio;
      return audio;
    }

    struct DRMDisplay
    {
      int fd = -1;

      drmModeRes* resources = nullptr;
      drmModeConnector* connector = nullptr;
      drmModeEncoder* encoder = nullptr;
      drmModeCrtc* crtc = nullptr;

      uint32_t connector_id = 0;
      uint32_t crtc_id = 0;

      uint32_t width = 0;
      uint32_t height = 0;
      uint32_t framebuffer_id = 0;

      uint32_t handle = 0;
      uint32_t pitch = 0;
      uint64_t size = 0;

      void* mapped = nullptr;
    };

    DRMDisplay face_display;
    bool drm_ready = false;
    bool framebuffer_displayed = false;

    bool InitializeDRM(DRMDisplay& display)
    {
      display.fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);

      if (display.fd < 0)
	{
	  std::cerr << "[WDSYS FACE] error: DRM-dev-open fail\n";
	  return false;
	}

      display.resources = drmModeGetResources(display.fd);

      if (!display.resources)
	{
	  std::cerr << "[WDSYS FACE] error: DRM-resoc unavail\n";
	  return false;
	}

      for (int i = 0; i < display.resources->count_connectors; ++i)
	{
	  drmModeConnector* connector = drmModeGetConnector(display.fd, display.resources->connectors[i]);

	  if (!connector)
	    {
	      continue;
	    }

	  // aye aye AYEEEEEE - me farding in the class (this comment was changed so github doesnt get mad)

	  if (connector->connection == DRM_MODE_CONNECTED && connector->count_modes > 0)
	    {
	      display.connector = connector;
	      display.connector_id = connector->connector_id;

	      display.width = connector->modes[0].hdisplay;
	      display.height = connector->modes[0].vdisplay;

	      break;
	    }

	  drmModeFreeConnector(connector);
	}

      if (!display.connector)
	{
	  std::cerr << "[WDSYS FACE] error: cnnct-display null\n";
	  return false;
	}

      display.encoder = drmModeGetEncoder(display.fd, display.connector->encoder_id);

      if (!display.encoder)
	{
	  std::cerr << "[WDSYS FACE] error: encoder unavail\n";
	  return false;
	}

      display.crtc_id = display.encoder->crtc_id;

      if (display.crtc_id == 0)
	{
	  for (int i = 0; i < display.resources->count_crtcs; ++i)
	    {
	      if (display.encoder->possible_crtcs & (1 << i))
		{
		  display.crtc_id = display.resources->crtcs[i];
		  break;
		}
	    }
	}

      if (display.crtc_id == 0)
	{
	  std::cerr << "[WDSYS FACE] error: compatible-CRTC unavail\n";
	  return false;
	}

      display.crtc = drmModeGetCrtc(display.fd, display.crtc_id);

      if (!display.crtc)
	{
	  std::cerr << "[WDSYS FACE] error: CRTC unavail\n";
	  return false;
	}

      std::cout << "[WDSYS FACE] DRM init: " << display.width << "x" << display.height << '\n';

      return true;
    }

    bool CreateFramebuffer(DRMDisplay& display)
    {
      drm_mode_create_dumb create = {};
      create.width = display.width;
      create.height = display.height;
      create.bpp = 32;

      if (drmIoctl(display.fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0)
	{
	  std::cerr << "[WDSYS FACE] error: dumb-buffer cret fail\n";
	  return false;
	}

      display.handle = create.handle;
      display.pitch = create.pitch;
      display.size = create.size;

      if (drmModeAddFB(display.fd, display.width, display.height, 24, 32, display.pitch, display.handle, &display.framebuffer_id) != 0)
	{
	  std::cerr << "[WDSYS FACE] error: fb cret fail\n";
	  return false;
	}

      drm_mode_map_dumb map = {};
      map.handle = display.handle;

      if (drmIoctl(display.fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != 0)
	{
	  std::cerr << "[WDSYS FACE] error: buffer-map prcss fail\n";
	  return false;
	}

      display.mapped = mmap(nullptr, display.size, PROT_READ | PROT_WRITE, MAP_SHARED, display.fd, map.offset);

      if (display.mapped == MAP_FAILED)
	{
	  display.mapped = nullptr;
	  std::cerr << "[WDSYS FACE] error: mmap fail\n";
	  return false;
	}

      std::memset(display.mapped, 0, display.size);

      std::cout << "[WDSYS FACE] framebuffer created: " << display.width << "x" << display.height << '\n';

      return true;
    }

    bool DisplayFramebuffer(DRMDisplay& display)
    {
      if (!display.connector || !display.crtc || !display.framebuffer_id)
	{
	  std::cerr << "[WDSYS FACE] error: display-state incomp\n";
	  return false;
	}

      if (drmModeSetCrtc(display.fd, display.crtc_id, display.framebuffer_id, 0, 0, &display.connector_id, 1, &display.connector->modes[0]) != 0)
	{
	  std::cerr << "[WDSYS FACE] error: CRTC-modeset fail\n";
	  return false;
	}

      std::cout << "[WDSYS FACE] framebuffer displayed\n";
      return true;
    }

    void DestroyDRM(DRMDisplay& display)
    {
      if (display.mapped)
	{
	  munmap(display.mapped, display.size);
	  display.mapped = nullptr;
	}

      if (display.framebuffer_id)
	{
	  drmModeRmFB(display.fd, display.framebuffer_id);
	  display.framebuffer_id = 0;
	}

      if (display.handle)
	{
	  drm_mode_destroy_dumb destroy = {};
	  destroy.handle = display.handle;
	  drmIoctl(display.fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
	  display.handle = 0;
	}

      if (display.crtc)
	{
	  drmModeFreeCrtc(display.crtc);
	  display.crtc = nullptr;
	}

      if (display.encoder)
	{
	  drmModeFreeEncoder(display.encoder);
	  display.encoder = nullptr;
	}

      if (display.connector)
	{
	  drmModeFreeConnector(display.connector);
	  display.connector = nullptr;
	}

      if (display.resources)
	{
	  drmModeFreeResources(display.resources);
	  display.resources = nullptr;
	}

      if (display.fd >= 0)
	{
	  close(display.fd);
	  display.fd = -1;
	}

      std::cout << "[WDSYS FACE] DRM resources released\n";
    }

    bool CopyImageToFramebuffer(DRMDisplay& display, const unsigned char* image, int image_width, int image_height)
    {
      if (!display.mapped || !image || image_width <= 0 || image_height <= 0)
	{
	  return false;
	}

      if (display.pitch < display.width * 4 || display.size < static_cast<uint64_t>(display.pitch) * display.height)
	{
	  return false;
	}

      auto* framebuffer = static_cast<unsigned char*>(display.mapped);

      for (uint32_t y = 0; y < display.height; ++y)
	{
	  uint32_t src_y = static_cast<uint32_t>(static_cast<uint64_t>(y) * image_height / display.height);

	  auto* row = framebuffer + y * display.pitch;

	  for (uint32_t x = 0; x < display.width; ++x)
	    {
	      uint32_t src_x = static_cast<uint32_t>(static_cast<uint64_t>(x) * image_width / display.width);

	      const unsigned char* src = image + (static_cast<size_t>(src_y) * image_width + src_x) * 4;

	      uint32_t pixel = 0xFF000000u | (static_cast<uint32_t>(src[0]) << 16) | (static_cast<uint32_t>(src[1]) << 8) | static_cast<uint32_t>(src[2]);

	      std::memcpy(row + x * 4, &pixel, sizeof(pixel)); // me fuggin dyin with dese fancy bites!!!
	    }
	}

      return true;
    }
  }

  bool DisplayMood(const std::string& mood)
  {
    // find requested expr
    auto it = face_assets.find(mood);

    if (it == face_assets.end())
    {
      std::cerr << "[WDSYS FACE] error: bad-expr: " << mood << '\n';
      return false;
    }

    const FaceAsset& asset = it->second;

    // load png
    int width = 0;
    int height = 0;
    int channels = 0;

    unsigned char* image = stbi_load(asset.image_path.c_str(), &width, &height, &channels, 4);

    if (!image) // WHY CANT I FUCKI NG GET THIS RIGHT
    {
      std::cerr << "[WDSYS FACE] error: load-img fail: " << asset.image_path << '\n';
      return false;
    }

    std::cout << "[WDSYS FACE] load-expr success: " << mood << " (" << width << "x" << height << ")\n";

    // init drm
    if (!drm_ready)
    {
      if (!InitializeDRM(face_display) || !CreateFramebuffer(face_display))
      {
	std::cerr << "[WDSYS FACE] error: drm-init fail\n";
	DestroyDRM(face_display);
	stbi_image_free(image);
	return false;
      }

      drm_ready = true;
    }

    // copy image to fb
    if (!CopyImageToFramebuffer(face_display, image, width, height))
    {
      std::cerr << "[WDSYS FACE] error: fb-cpy fail\n";
      stbi_image_free(image);
      return false;
    }

    // display fb on first init
    if (!framebuffer_displayed)
    {
      if (!DisplayFramebuffer(face_display))
      {
	std::cerr << "[WDSYS FACE] error: fb-display fail\n";
	stbi_image_free(image);
	return false;
      }

      framebuffer_displayed = true;
    }

    stbi_image_free(image);

    // play audio if avail
    if (!asset.audio_path.empty())
    {
      AudioEngine& audio = GetAudioEngine();

      if (!audio.initialized)
      {
	std::cerr << "[WDSYS FACE] error: audio-engine fail\n";
	return false;
      }

      ma_result result = ma_engine_play_sound(&audio.engine, asset.audio_path.c_str(), NULL);

      if (result != MA_SUCCESS)
      {
	std::cerr << "[WDSYS FACE] error: audio-playback fail: " << asset.audio_path << '\n';
	return false;
      }
    }

    return true;
  }
}
