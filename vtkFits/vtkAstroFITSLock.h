/*==============================================================================

  Copyright (c) Kapteyn Astronomical Institute
  University of Groningen, Groningen, Netherlands. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it.

==============================================================================*/

#ifndef __vtkAstroFITSLock_h
#define __vtkAstroFITSLock_h

#include "vtkAstroFitsio.h"

// STD includes
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

/// Files read or written in a worker thread while the main thread uses
/// CFITSIO too. CFITSIO has tables shared by all the files: they are protected
/// when it is built with pthreads, which is not the case on Windows
/// (SuperBuild/External_cfitsio.cmake). There, this lock is held while CFITSIO
/// is used, and given to the other thread between two blocks of voxels
/// (GiveWay). Nothing is locked when CFITSIO is thread-safe.
class vtkAstroFITSLock
{
public:
  vtkAstroFITSLock() = default;
  ~vtkAstroFITSLock() { this->Release(); }
  vtkAstroFITSLock(const vtkAstroFITSLock&) = delete;
  vtkAstroFITSLock& operator=(const vtkAstroFITSLock&) = delete;

  void Acquire()
  {
    if (this->Locked || !vtkAstroFITSLock::IsNeeded())
      {
      return;
      }
    ++vtkAstroFITSLock::Waiting();
    vtkAstroFITSLock::Mutex().lock();
    --vtkAstroFITSLock::Waiting();
    this->Locked = true;
  }

  void Release()
  {
    if (this->Locked)
      {
      this->Locked = false;
      vtkAstroFITSLock::Mutex().unlock();
      }
  }

  /// Let another thread that waits use CFITSIO now
  void GiveWay()
  {
    if (!this->Locked || vtkAstroFITSLock::Waiting() == 0)
      {
      return;
      }
    this->Release();
    // (a mutex is not fair: this thread would take it again)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    this->Acquire();
  }

private:
  static bool IsNeeded()
  {
#ifdef VTK_ASTRO_FITS_TEST_LOCK
    return true;
#else
    static const bool needed = !fits_is_reentrant();
    return needed;
#endif
  }
  // (recursive: a file can be read while another one is open)
  static std::recursive_mutex& Mutex()
  {
    static std::recursive_mutex mutex;
    return mutex;
  }
  static std::atomic<int>& Waiting()
  {
    static std::atomic<int> waiting(0);
    return waiting;
  }

  bool Locked{false};
};

#endif
