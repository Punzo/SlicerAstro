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

#ifndef __qSlicerAstroVOModuleWidget_h
#define __qSlicerAstroVOModuleWidget_h

// Slicer includes
#include "qSlicerAbstractModuleWidget.h"

#include "qSlicerAstroVOModuleExport.h"

class QLabel;

/// \ingroup SlicerAstro_QtModules_AstroVO
/// Panel of the sky search: what it does and the button that opens the sky
/// browser (its own window).
class Q_SLICERASTRO_QTMODULES_ASTROVO_EXPORT qSlicerAstroVOModuleWidget : public qSlicerAbstractModuleWidget
{
  Q_OBJECT
public:
  typedef qSlicerAbstractModuleWidget Superclass;
  explicit qSlicerAstroVOModuleWidget(QWidget* parent = nullptr);
  ~qSlicerAstroVOModuleWidget() override;

  void enter() override;

protected:
  void setup() override;

  QLabel* FolderLabel{nullptr};
};

#endif
