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

#ifndef __qSlicerAstroSwitch_h
#define __qSlicerAstroSwitch_h

// Qt includes
#include <QCheckBox>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QVariantAnimation;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// On/off switch (a check box drawn as a track with a sliding knob, in the
/// colours of the theme): settings and modes that take effect at once (an
/// archive searched or not, connect when a hub starts). The options of a form,
/// used when its button is pressed (Run, Download, Sign in), are check boxes.
/// A QCheckBox: checked, toggled() and the text as usual.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSwitch : public QCheckBox
{
  Q_OBJECT

public:
  explicit qSlicerAstroSwitch(QWidget* parent = nullptr);
  explicit qSlicerAstroSwitch(const QString& text, QWidget* parent = nullptr);
  ~qSlicerAstroSwitch() override;

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

  /// Draw a switch (e.g. in a delegate): the track at rect (34 x 18 at most),
  /// position of the knob from 0 (off) to 1 (on)
  static void paintSwitch(QPainter* painter, const QRectF& rect, double position, bool enabled, bool focus = false);

protected:
  void paintEvent(QPaintEvent* event) override;
  bool hitButton(const QPoint& position) const override;
  void checkStateSet() override;
  void nextCheckState() override;

  QVariantAnimation* Animation;
  double Position{0.};

private:
  void init();
  void animateTo(bool checked);
};

#endif
