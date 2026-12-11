/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "DVDVideoCodec.h"
#include "cores/VideoPlayer/DVDStreamInfo.h"
#include "cores/IPlayer.h"
#include "windowing/Resolution.h"
#include "rendering/RenderSystem.h"
#include "utils/AMLUtils.h"
#include "utils/BitstreamConverter.h"
#include "utils/Geometry.h"

#include <deque>
#include <mutex>
#include <atomic>
#include <optional>
#include <vector>

typedef struct am_private_t am_private_t;

struct AMLCrtcWrite;

class DllLibAmCodec;

class PosixFile;
typedef std::shared_ptr<PosixFile> PosixFilePtr;

class CProcessInfo;

// the format a caller predicts for the video of the next item
struct NextVideoFormat
{
  AVCodecID codec{AV_CODEC_ID_NONE};
  StreamHdrType hdrType{StreamHdrType::HDR_TYPE_NONE};
  bool interlaced{false};
};

struct vpp_pq_ctrl_s {
	unsigned int length;
	union {
		void *ptr;/*point to pq_ctrl_s*/
		long long ptr_length;
	};
};

struct pq_ctrl_s {
	unsigned char sharpness0_en;
	unsigned char sharpness1_en;
	unsigned char dnlp_en;
	unsigned char cm_en;
	unsigned char vadj1_en;
	unsigned char vd1_ctrst_en;
	unsigned char vadj2_en;
	unsigned char post_ctrst_en;
	unsigned char wb_en;
	unsigned char gamma_en;
	unsigned char lc_en;
	unsigned char black_ext_en;
	unsigned char chroma_cor_en;
	unsigned char reserved;
};

#define _VE_CM  'C'
#define AMVECM_IOC_S_PQ_CTRL  _IOW(_VE_CM, 0x69, struct vpp_pq_ctrl_s)
#define AMVECM_IOC_G_PQ_CTRL  _IOR(_VE_CM, 0x6a, struct vpp_pq_ctrl_s)

#define AMLVIDEO_IOC_GET_VFQ     _IOR('V', 0x01, int)

class CAMLCodec
{
public:
  CAMLCodec(CProcessInfo &processInfo);
  virtual ~CAMLCodec();

  bool          OpenDecoder(CDVDStreamInfo &hints, bool doviIsFEL, const AMLVideoOutput& output);
  bool          Enable_vadj1();
  void          CloseDecoder();
  void          Reset();

  bool          AddData(uint8_t *pData, size_t size, double dts, double pts);
  int           AddHDR10PData(uint8_t *pData, size_t iSize);
  CDVDVideoCodec::VCReturn GetPicture(VideoPicture* pVideoPicture);

  void          SetSpeed(int speed);
  void          SetDrain(bool drain, bool inputEnd);
  bool          IsInputEnded() const { return m_inputEndSent; }
  void          SetDoviZeroLevel5(bool value);
  void          SetDoubleWriteMode(int mode) { m_doubleWriteMode = mode; }
  void          SetHevcMvPair(bool pair, int pocOffset)
  {
    m_hevcMvPair = pair;
    m_hevcMvPairPocOffset = pocOffset;
    m_hevcMvPairBaseLeft = true;
  }
  void          SetHevcMvPairBaseLeft(bool baseLeft) { m_hevcMvPairBaseLeft = baseLeft; }
  void          SetVideoRect(const CRect &SrcRect, const CRect &DestRect);
  void          SetVideoRate(int videoRate);
  uint32_t      GetBufferIndex() const { return m_bufferIndex; };
  bool          IsProgressive() const { return m_progressive; }
  uint32_t      GetResetEpoch() const { return m_resetEpoch; }
  float         GetBufferLevel(int new_chunk, int &data_len, int &free_len, int &size);
  static float  OMXPtsToSeconds(int omxpts);
  static int    OMXDurationToNs(int duration);
  int           GetAmlDuration() const;
  bool          ReleaseFrame(const uint32_t index, uint32_t resetEpoch, bool bDrop = false);
  bool          IsOpen() const { return m_opened; }
  bool          IsRealtimeStream() const { return m_processInfo.IsRealtimeStream(); }
  double        GetPresentHold(uint32_t index);

  static int    PollFrame();
  static void   SetPollDevice(int device);

  enum class VsyncWake
  {
    VSYNC,
    STEP,
    TIMEOUT,
    NO_DEVICE,
    HANDOVER,
    INTERRUPTED,
    STOPPED,
  };
  //! Waits for the next amvideo vsync, interruptible by StopVsyncWait(),
  //! RequestVsyncStep() and a poll device change. Only one thread may wait while armed.
  //! After VSYNC, STEP or TIMEOUT the caller may pick until its next call, and a device
  //! change waits for that; a vsync that comes with a device change is HANDOVER, no pick.
  //! NO_DEVICE comes at once when the device goes, then once per bound without one.
  static VsyncWake PollVsync();
  //! Clears a vsync flag latched since the last wait; true if one was set
  static bool   ConsumeVsyncFlag();
  static bool   ArmVsyncWait();
  //! Ends the current or next wait with STEP; dropped without a poll device or in a change
  static void   RequestVsyncStep();
  static void   StopVsyncWait();
  //! Signals the end of a vsync thread step; `vsync` if it followed a real vsync
  static void   PublishPresentStep(bool vsync);
  //! Marks that the vsync thread queued a shown frame; PollVsync refuses a STEP until the
  //! next vsync (or timeout) so one vsync never gets two frames
  static void   NotePresented();
  static uint64_t PresentSteps();
  //! Waits for `fenceFd`, the out-fence of the GUI flip just issued (-1 for none), and for a
  //! step after `seen`. False while the vsync thread runs without a vsync to pace on (no poll
  //! device, missed vsyncs): the caller then waits for the vblank itself
  static bool   WaitPresentStep(uint64_t& seen, int fenceFd);

  //! The next close of the newest decoder, on this thread, hands its output on to the decoder of
  //! the next item, which plays under it if it plays the same format; with a known `next` it
  //! also keeps the last picture until the first frame of a next item of that format, and after
  //! a `jump` of the disc program to a next not known yet until the open of the next decoder
  static void   ContinuePresentation(const std::optional<NextVideoFormat>& next, bool jump = false);
  //! Ends a hold that no decoder claimed; a `stop` also disarms the next close and ends a hold
  //! a decoder claimed but did not take
  static void   EndPresentation(bool stop);
  //! Blanks a kept picture still on screen, one a next decoder took only with `taken`; the
  //! output stays set up for the next decoder, and a picture under a held HDR10 or Dolby Vision
  //! output leaves that forced output to the hold or the decoder that took it
  static void   DropKeptPicture(bool taken);
  //! Whether Kodi last switched the video layer off
  static bool   IsMainVideoHidden();
  //! Makes this decoder the newest, and the one that takes or ends a held output no decoder
  //! claimed
  void          ClaimHold();

  //! The module whose forced output a decoder plays under
  enum class OutputModule
  {
    NONE,
    DV,
    HDR,
  };

private:
  enum class Hold
  {
    NONE,
    PICTURE,
    OUTPUT_DV,
    OUTPUT_HDR,
  };

  static void   ShowMainVideo(const bool show);
  void          SetVideoZoom(const float zoom);
  void          SetVideoContrast(const int contrast);
  void          SetVideoBrightness(const int brightness);
  void          SetVideoSaturation(const int saturation);
  bool          OpenAmlVideo(const CDVDStreamInfo &hints);
  void          CloseAmlVideo();
  static void   CloseOutput(bool dvEnabled, int dvPolicy, int decoderTimeout);
  static void   CloseLayers(std::vector<AMLCrtcWrite> writes);
  Hold          HoldOnClose(bool dvEnabled, int& dvPolicy);
  void          EndHold(bool failed);
  static void   SetStreamStartLevel(uint32_t level);
  void          HandBack();
  static void   ReleaseKept();
  static void   RestoreOutput(OutputModule module, int decoderTimeout);
  std::string   GetVfmMap(const std::string &name);
  void          SetVfmMap(const std::string &name, const std::string &map);
  int           DequeueBuffer();
  unsigned int  GetDecoderVideoRate();
  std::string   GetHDRStaticMetadata(bool dv_enable);

  struct DequeuedFrame
  {
    uint32_t index{0};
    uint64_t pts{0};
    bool deinterlaced{false};
    bool released{false};
    bool drop{false};
    // set only in m_lastQueued
    double hold{0.0};
  };

  DllLibAmCodec   *m_dll;
  std::atomic<bool> m_opened;
  bool             m_drain = false;
  bool             m_inputWritten{false};
  // the end of the input, known until the next packet, sent to the decoder until its reset
  bool             m_inputEndKnown{false};
  bool             m_inputEndSent{false};
  bool             m_setUp{false};
  uint64_t         m_holdGen{0};
  std::atomic<bool> m_keptPicture{false};
  bool             m_ownOutput{false};
  OutputModule     m_outputModule{OutputModule::NONE};
  std::atomic<bool> m_handback{false};
  bool             m_handbackFrame{false};
  bool             m_handbackOff{false};
  std::atomic<bool> m_lowerLayers{false};
  am_private_t    *am_private;
  CDVDStreamInfo   m_hints;
  AMLVideoOutput   m_output;
  int              m_speed;
  uint64_t         m_cur_pts;
  uint64_t         m_last_pts;
  uint32_t         m_bufferIndex;
  bool             m_progressive{false};

  CRect            m_dst_rect;
  CRect            m_display_rect;

  int              m_view_mode = -1;
  RenderStereoMode m_guiStereoMode = RenderStereoMode::OFF;
  RenderStereoView m_guiStereoView = RenderStereoView::OFF;
  float            m_zoom = -1.0f;
  int              m_contrast = -1;
  int              m_brightness = -1;
  bool             m_vadj1_enabled = false;
  RESOLUTION       m_video_res = RES_INVALID;
  bool             m_fullStereoFramePacking = false;
  int              m_doubleWriteMode{0};
  bool             m_hevcMvPair{false};
  int              m_hevcMvPairPocOffset{0};
  bool             m_hevcMvPairBaseBottom{false};
  std::atomic<bool> m_hevcMvPairBaseLeft{true};

  static const unsigned int STATE_PREFILLED  = 1;
  static const unsigned int STATE_HASPTS     = 2;

  unsigned int m_state;

  PosixFilePtr     m_amlVideoFile;
  std::mutex       m_amlVideoFileMutex;
  std::deque<DequeuedFrame> m_dequeuedFrames;
  //! Under m_amlVideoFileMutex: the frame queued last without a drop, with the hold it added
  DequeuedFrame m_lastQueued;
  // under m_amlVideoFileMutex: a reset drops the queue its pictures came from; the video thread
  // writes the epoch
  uint32_t         m_resetEpoch{0};
  std::string      m_defaultVfmMap;

  static std::atomic_flag  m_pollSync;
  static int m_pollDevice;
  static double m_ttd;
  CProcessInfo &m_processInfo;
  int m_decoder_timeout;
  std::chrono::time_point<std::chrono::system_clock> m_tp_last_frame;
  std::chrono::time_point<std::chrono::system_clock> m_tp_drain;

  bool            m_buffer_level_ready;
  float           m_minimum_buffer_level;
};
