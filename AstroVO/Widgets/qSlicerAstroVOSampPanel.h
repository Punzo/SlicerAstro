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

#ifndef __qSlicerAstroVOSampPanel_h
#define __qSlicerAstroVOSampPanel_h

// Qt includes
#include <QScopedPointer>
#include <QWidget>

#include "qSlicerAstroVOModuleWidgetsExport.h"

class qSlicerAstroVOSamp;
class qSlicerAstroVOSampPanelPrivate;

/// \ingroup SlicerAstro_QtModules_AstroVO_Widgets
/// The SAMP section (qSlicerAstroVOSamp): the connection to the hub, the
/// other applications, sending data of the scene to them, the crosshair
/// shared, the messages exchanged. In the panel of the Sky search module
/// (vertical) and in the sky browser (horizontal: three columns).
class Q_SLICERASTRO_QTMODULES_ASTROVO_WIDGETS_EXPORT qSlicerAstroVOSampPanel : public QWidget
{
  Q_OBJECT
public:
  typedef QWidget Superclass;
  explicit qSlicerAstroVOSampPanel(QWidget* parent = nullptr);
  ~qSlicerAstroVOSampPanel() override;

  Q_INVOKABLE qSlicerAstroVOSamp* samp() const;

  /// Qt::Vertical (default): one column; Qt::Horizontal: connection and
  /// applications, sending, messages side by side
  Q_INVOKABLE void setOrientation(Qt::Orientation orientation);
  Q_INVOKABLE Qt::Orientation orientation() const;

  /// The node chosen to send (its ID), and the application (its id, empty:
  /// all that take it)
  Q_INVOKABLE void setNodeToSend(const QString& nodeID);
  Q_INVOKABLE QString nodeToSend() const;
  Q_INVOKABLE void setRecipient(const QString& clientId);
  /// Send the node chosen; the id of the request (-1: the reason is shown)
  Q_INVOKABLE int send();

public slots:
  /// A message in the list (newest first); kind: received, sent, error, info
  void addActivity(const QString& text, const QString& kind);

protected slots:
  void updateState();
  /// The nodes that can be sent (data cubes and images, tables, point lists)
  void updateNodes();
  void updateClients();
  void updateRecipients();

protected:
  void showEvent(QShowEvent* event) override;

  QScopedPointer<qSlicerAstroVOSampPanelPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVOSampPanel);
  Q_DISABLE_COPY(qSlicerAstroVOSampPanel);
};

#endif
