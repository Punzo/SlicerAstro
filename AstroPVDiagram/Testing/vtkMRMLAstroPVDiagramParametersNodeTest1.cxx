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

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it,
  Kapteyn Astronomical Institute, and was supported through the European
  Research Council grant nr. 291531.

==============================================================================*/

// MRML includes
#include "vtkMRMLCoreTestingMacros.h"
#include "vtkMRMLAstroPVDiagramParametersNode.h"

int vtkMRMLAstroPVDiagramParametersNodeTest1(int , char * [] )
{
  vtkNew< vtkMRMLAstroPVDiagramParametersNode > node1;

  EXERCISE_BASIC_OBJECT_METHODS( node1.GetPointer() );

  TEST_SET_GET_STRING(node1.GetPointer(), InputVolumeNodeID);
  TEST_SET_GET_STRING(node1.GetPointer(), MomentMapNodeID);
  TEST_SET_GET_STRING(node1.GetPointer(), OutputVolumeNodeID);
  TEST_SET_GET_STRING(node1.GetPointer(), FiducialsMarkupsID);

  TEST_SET_GET_BOOLEAN(node1.GetPointer(), Interpolation);
  // Width: pixels, clamped to 1-999
  CHECK_INT(node1->GetWidth(), 1);
  node1->SetWidth(7);
  CHECK_INT(node1->GetWidth(), 7);
  node1->SetWidth(0);
  CHECK_INT(node1->GetWidth(), 1);
  node1->SetWidth(5000);
  CHECK_INT(node1->GetWidth(), 999);

  return EXIT_SUCCESS;
}
