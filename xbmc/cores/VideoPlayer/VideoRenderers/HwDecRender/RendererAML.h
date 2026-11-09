/*
 *  Copyright (C) 2007-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "cores/VideoPlayer/VideoRenderers/BaseRenderer.h"
#include "utils/AMLCapture.h"
#include "windowing/Resolution.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>

class CAMLCodec;
struct AMLFrameMetadata;

class CRendererAML : public CBaseRenderer
{
public:
  CRendererAML();
  virtual ~CRendererAML();

  // Registration
  static CBaseRenderer* Create(CVideoBuffer *buffer);
  static bool Register();

  virtual void AddVideoPicture(const VideoPicture &picture, int index) override;
  virtual void ReleaseBuffer(int idx) override;
  virtual bool Configure(const VideoPicture &picture, float fps, unsigned int orientation) override;
  virtual bool IsConfigured() override { return m_bConfigured; };
  virtual bool ConfigChanged(const VideoPicture &picture) { return false; };
  virtual CRenderInfo GetRenderInfo() override;
  virtual void UnInit() override {};
  virtual void Update() override;
  virtual void RenderUpdate(int index, int index2, bool clear, unsigned int flags, unsigned int alpha) override;
  virtual bool SupportsMultiPassRendering()override { return false; };
  virtual bool Flush(bool saveBuffers) override;

  // Player functions
  virtual bool IsGuiLayer() override { return false; };
  virtual bool CaptureVideoFrame(const KODI::RENDERING::CAPTURE::CaptureSpec& spec,
                                 KODI::RENDERING::CAPTURE::CaptureResult& result) override;
  virtual bool CompositeVideoCapture(KODI::RENDERING::CAPTURE::CaptureResult& result) override;
  virtual bool StartVsyncPresent() override;
  virtual void StopVsyncPresent() override;
  virtual bool WaitVsync() override;
  virtual VsyncPresentWake GetVsyncPresentWake() const override { return m_lastWake; }
  virtual bool PresentFrame(int index) override;
  virtual void WakeVsyncPresent() override;
  virtual int GetPresentLatency() const override;
  virtual double GetPresentHold(int index) const override;
  virtual bool IsProgressiveFrame(int index) const override;
  virtual void PlaceConfiguredVideo() override;

  // Feature support
  virtual bool Supports(ESCALINGMETHOD method) const override { return false; };
  virtual bool Supports(ERENDERFEATURE feature) const override;

private:
  void Reset();
  std::shared_ptr<CAMLCodec> QueueFrame(int index, bool setVideoRect, bool* drop = nullptr);
  void PublishReleasedFrame();
  void PlaceVideo(CAMLCodec& codec);

  static const int m_numRenderBuffers = NUM_BUFFERS;

  struct BUFFER
  {
    BUFFER() : videoBuffer(nullptr) {};
    CVideoBuffer *videoBuffer;
    int duration;
  } m_buffers[m_numRenderBuffers];

  std::weak_ptr<CAMLCodec> m_prevCodec;
  std::weak_ptr<CAMLCodec> m_configCodec;
  uint64_t m_hdrGuiOwner{0};
  float m_sdrWhite{0.0f};
  float m_sdrGamma{0.0f};
  bool m_bConfigured;

  std::atomic<bool> m_vsyncPresent{false};
  //! Vsync thread only: whether its last wake was a real vsync (what the GUI may pace on)
  bool m_lastWakeVsync{false};
  //! Vsync thread only: the wake that ended its last wait
  VsyncPresentWake m_lastWake{VsyncPresentWake::STEP};
  //! Codec for the render loop to apply geometry to: the last queued frame, or a new mode
  std::mutex m_pendingGeometryLock;
  std::shared_ptr<CAMLCodec> m_pendingGeometry;
  RESOLUTION m_placedResolution{RES_INVALID};
  //! Frame last released to amvideo, whose metadata goes out when the frame is shown
  uint32_t m_releasedToken{0};
  std::shared_ptr<const AMLFrameMetadata> m_releasedMeta;
  std::optional<AMLCaptureSource> m_releasedSource;
  bool m_dolbyVision{false};
  std::shared_ptr<CAMLCapture> m_capture;
};
