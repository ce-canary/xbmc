#pragma once

/*
*      Copyright (C) 2005-2013 Team XBMC
*      http://xbmc.org
*
*  This Program is free software; you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation; either version 2, or (at your option)
*  any later version.
*
*  This Program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with XBMC; see the file COPYING.  If not, see
*  <http://www.gnu.org/licenses/>.
*
*/

#include "DVDDemux.h"
#include "DVDInputStreams/DVDInputStream.h"
#include "cores/MenuType.h"

#include <cstdint>
#include <utility>
#include <vector>

extern "C" {
#include "libavformat/avformat.h"
}

class CDemuxMVC : public CDVDDemux
{
public:
  //! a random access point of the clip's EP map: its presentation time and byte position
  struct EntryPoint
  {
    uint64_t pts{0}; // 90 kHz
    uint64_t pos{0};
  };

  CDemuxMVC();
  virtual ~CDemuxMVC();
  bool Open(CDVDInputStream* pInput);
  virtual bool Reset();
  virtual void Abort();
  virtual void Flush();
  virtual DemuxPacket* Read();
  virtual bool SeekTime(double time, bool backwords = false, double* startpts = nullptr);
  virtual void SetSpeed(int iSpeed) { };
  virtual int GetStreamLength() { return 0; };
  virtual CDemuxStream* GetStream(int iStreamId) const override { return nullptr; };
  virtual std::vector<CDemuxStream*> GetStreams() const override;
  virtual int GetNrOfStreams() const override { return 1; };
  virtual std::string GetFileName();

  void SetStartTime(int64_t start_time, MenuType menu_type, bool clampPreroll)
  {
    m_start_time = start_time;
    m_menu_type = menu_type;
    m_clampPreroll = clampPreroll;
  }
  int64_t GetStartTime() const { return m_start_time; }
  bool GetClampPreroll() const { return m_clampPreroll; }
  //! puts the packets on the title time of the base view's clip and keeps those of its play item
  void SetClipTime(uint64_t inTime, uint64_t outTime, uint64_t startTime)
  {
    m_clipInTime = inTime;
    m_clipOutTime = outTime;
    m_clipStartTime = startTime;
    m_hasClipTime = true;
  }
  //! the random access points of the clip's EP map
  void SetEntryPoints(std::vector<EntryPoint> entryPoints)
  {
    m_entryPoints = std::move(entryPoints);
  }

  //! moves to the dependent view of the base view packet at `pts` and `dts` (title time), by the
  //! last entry point at or before it (the file start without one), or by a timestamp search
  //! without entry points
  bool SeekPacket(double pts, double dts);

  AVStream* GetAVStream();
  CDVDInputStream*    m_pInput;

private:
  void Dispose();
  int64_t RawTime(double time) const;
  double ConvertTimestamp(int64_t pts, int den, int num);

  AVIOContext        *m_ioContext = nullptr;
  AVFormatContext    *m_pFormatContext = nullptr;
  int                 m_nStreamIndex = -1;
  int64_t			  m_start_time = 0;
  MenuType		  m_menu_type = MenuType::NONE;
  bool m_clampPreroll{false};
  bool m_hasClipTime{false};
  uint64_t m_clipInTime{0};
  uint64_t m_clipOutTime{0};
  uint64_t m_clipStartTime{0};
  std::vector<EntryPoint> m_entryPoints;
};
