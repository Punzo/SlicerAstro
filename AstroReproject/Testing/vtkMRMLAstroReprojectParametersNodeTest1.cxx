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
#include "vtkMRMLAstroReprojectParametersNode.h"

int vtkMRMLAstroReprojectParametersNodeTest1(int , char * [] )
{
  vtkNew< vtkMRMLAstroReprojectParametersNode > node1;

  EXERCISE_BASIC_OBJECT_METHODS( node1.GetPointer() );

  TEST_SET_GET_STRING(node1.GetPointer(), InputVolumeNodeID);
  TEST_SET_GET_STRING(node1.GetPointer(), ReferenceVolumeNodeID);
  TEST_SET_GET_STRING(node1.GetPointer(), OutputVolumeNodeID);

  TEST_SET_GET_BOOLEAN(node1.GetPointer(), ReprojectRotation);
  TEST_SET_GET_BOOLEAN(node1.GetPointer(), ReprojectData);

  TEST_SET_GET_INT(node1.GetPointer(), OutputSerial, 1);
  TEST_SET_GET_INT(node1.GetPointer(), InterpolationOrder, 1);
  TEST_SET_GET_INT(node1.GetPointer(), Cores, 0);
  TEST_SET_GET_INT(node1.GetPointer(), Status, 0);

  return EXIT_SUCCESS;
}
