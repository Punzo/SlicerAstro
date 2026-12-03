/*==============================================================================

  Copyright (c) Kapteyn Astronomical Institute
  University of Groningen, Groningen, Netherlands. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it.

==============================================================================*/

#ifndef __qSlicerAstroAnimation_h
#define __qSlicerAstroAnimation_h

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QStackedWidget;
class QWidget;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Short animations of the interface: panels that slide open and closed,
/// pages and messages that fade in. Brief (120-220 ms) and eased, for what
/// appears or changes place; off with the setting SlicerAstro/Animations
/// (false) or the environment variable SLICERASTRO_ANIMATIONS=0 (then the
/// changes are immediate).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroAnimation
{
public:
  /// The animations are on
  static bool enabled();
  /// The duration of an animation: milliseconds, 0 when they are off
  static int duration(int milliseconds);

  /// Shows (its height growing from 0) or hides (shrinking, then hidden) a
  /// widget; its state (isExpanded) changes at once
  static void setExpanded(QWidget* widget, bool expanded, int milliseconds = 180);
  /// The state given to the widget by setExpanded (false: never expanded)
  static bool isExpanded(QWidget* widget);

  /// Fades a widget in (e.g. a page shown, a message)
  static void fadeIn(QWidget* widget, int milliseconds = 180);

  /// The pages of a stacked widget fade in when it changes page (not for
  /// pages showing 3D or 2D views: no effect on OpenGL widgets)
  static void fadePages(QStackedWidget* stack, int milliseconds = 160);
};

#endif
