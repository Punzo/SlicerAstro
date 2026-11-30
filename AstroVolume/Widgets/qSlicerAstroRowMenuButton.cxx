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

// Qt includes
#include <QAbstractItemView>
#include <QApplication>
#include <QContextMenuEvent>
#include <QEvent>
#include <QItemSelectionModel>
#include <QMouseEvent>
#include <QScrollBar>

// SlicerAstro includes
#include "qSlicerAstroRowMenuButton.h"
#include "qSlicerAstroTheme.h"

//-----------------------------------------------------------------------------
qSlicerAstroRowMenuButton::qSlicerAstroRowMenuButton(QAbstractItemView* view)
  : QToolButton(view->viewport())
  , View(view)
{
  this->setObjectName("AstroRowMenuButton");
  this->setIcon(qSlicerAstroTheme::instance()->icon("more", "text"));
  this->setToolTip(tr("Actions (also with a right-click)"));
  this->setAutoRaise(true);
  this->setFocusPolicy(Qt::NoFocus);
  this->setCursor(Qt::PointingHandCursor);
  this->setFixedSize(24, 22);
  this->setIconSize(QSize(16, 16));
  this->hide();

  view->viewport()->setMouseTracking(true);
  view->viewport()->installEventFilter(this);
  QObject::connect(this, &QToolButton::clicked, this, &qSlicerAstroRowMenuButton::openMenu);
  // the rows move: hidden until the mouse moves again
  QObject::connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() { this->hideButton(); });
  QObject::connect(view->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this]() { this->hideButton(); });
  QObject::connect(qSlicerAstroTheme::instance(), &qSlicerAstroTheme::themeChanged, this,
                   [this]() { this->setIcon(qSlicerAstroTheme::instance()->icon("more", "text")); });
}

//-----------------------------------------------------------------------------
qSlicerAstroRowMenuButton* qSlicerAstroRowMenuButton::attach(QAbstractItemView* view)
{
  if (!view)
    {
    return nullptr;
    }
  qSlicerAstroRowMenuButton* button =
    view->viewport()->findChild<qSlicerAstroRowMenuButton*>("AstroRowMenuButton", Qt::FindDirectChildrenOnly);
  return button ? button : new qSlicerAstroRowMenuButton(view);
}

//-----------------------------------------------------------------------------
QModelIndex qSlicerAstroRowMenuButton::row() const
{
  return this->isHidden() ? QModelIndex() : QModelIndex(this->Row);
}

//-----------------------------------------------------------------------------
void qSlicerAstroRowMenuButton::hideButton()
{
  this->hide();
  this->Row = QPersistentModelIndex();
}

//-----------------------------------------------------------------------------
void qSlicerAstroRowMenuButton::showOnRow(const QModelIndex& index)
{
  if (this->View.isNull() || !index.isValid())
    {
    this->hideButton();
    return;
    }
  const QRect cell = this->View->visualRect(index);
  if (!cell.isValid())
    {
    this->hideButton();
    return;
    }
  QWidget* viewport = this->View->viewport();
  this->Row = index.sibling(index.row(), 0);
  // at the right of the part of the list that is seen (a list may be wider
  // than its panel)
  const QRect visible = viewport->visibleRegion().boundingRect();
  const int right = visible.isEmpty() ? viewport->width() : visible.right() + 1;
  this->move(right - this->width() - 6, cell.center().y() - this->height() / 2);
  this->show();
  this->raise();
}

//-----------------------------------------------------------------------------
void qSlicerAstroRowMenuButton::openMenu()
{
  if (this->View.isNull() || !this->Row.isValid())
    {
    return;
    }
  // the menu is of the selected rows: the row is selected first
  QItemSelectionModel* selection = this->View->selectionModel();
  const QModelIndex index = this->Row;
  if (selection && !selection->isRowSelected(index.row(), index.parent()))
    {
    selection->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
  // a right-click at the button
  QWidget* viewport = this->View->viewport();
  const QPoint position = this->geometry().bottomLeft();
  QContextMenuEvent event(QContextMenuEvent::Mouse, position, viewport->mapToGlobal(position));
  QApplication::sendEvent(viewport, &event);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroRowMenuButton::eventFilter(QObject* watched, QEvent* event)
{
  if (this->View.isNull() || watched != this->View->viewport())
    {
    return QToolButton::eventFilter(watched, event);
    }
  switch (event->type())
    {
    case QEvent::MouseMove:
      {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
      const QPoint position = static_cast<QMouseEvent*>(event)->position().toPoint();
#else
      const QPoint position = static_cast<QMouseEvent*>(event)->pos();
#endif
      if (!this->geometry().contains(position))
        {
        this->showOnRow(this->View->indexAt(position));
        }
      break;
      }
    case QEvent::Leave:
      this->hideButton();
      break;
    case QEvent::Resize:
      if (this->Row.isValid())
        {
        this->showOnRow(this->Row);
        }
      break;
    default:
      break;
    }
  return QToolButton::eventFilter(watched, event);
}
