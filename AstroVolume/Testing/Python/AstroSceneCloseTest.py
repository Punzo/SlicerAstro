import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleWidget,
)

import AstroSceneTest


#
# AstroSceneCloseTest: File > Close Scene (Ctrl+W) after using every module
# (own process: a closed scene must not change the following work)
#

class AstroSceneCloseTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "AstroSceneCloseTest"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroSceneTest"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = "Every SlicerAstro module used, the scene closed (Ctrl+W), the same work again."
        self.parent.acknowledgementText = ""


class AstroSceneCloseTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroSceneCloseTestTest(AstroSceneTest.AstroSceneTestTest):
    # only the test of this file (the ones of AstroSceneTest run in their
    # own process)
    test_SceneSaveAndLoad = None
    test_OlderScene = None

    def runTest(self):
        self.setUp()
        self.test_CloseSceneAndRepeat()

    def useOtherModules(self):
        """Profiles, Statistics and PV slice on the cube (the modules not used
        by buildScene)."""
        cube = slicer.util.getFirstNodeByName("WEIN069")
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(cube.GetID())
        for moduleName, parametersClass in (("AstroProfiles", "vtkMRMLAstroProfilesParametersNode"),
                                            ("AstroStatistics", "vtkMRMLAstroStatisticsParametersNode")):
            self.selectModule(moduleName)
            parameters = slicer.mrmlScene.GetFirstNodeByClass(parametersClass)
            self.assertIsNotNone(parameters, moduleName)
            parameters.SetInputVolumeNodeID(cube.GetID())
            self.apply(moduleName)
        self.selectModule("AstroPVSlice")
        self.assertIsNotNone(slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroPVSliceParametersNode"))

    # the modules with a second panel in SlicerAstroApp: the one embedded in
    # the Workbench (AstroWorkbenchLib.Inspector), not made with --testing
    EMBEDDED_MODULES = ("AstroSmoothing", "AstroMasking", "AstroMomentMaps", "AstroProfiles", "AstroPVSlice",
                        "AstroPVDiagram", "AstroReproject", "AstroModeling", "AstroStatistics")

    def embedPanels(self):
        """A second panel of each module, as the Workbench makes it."""
        self.embeddedPanels = {}
        for moduleName in self.EMBEDDED_MODULES:
            panel = slicer.util.getModule(moduleName).createNewWidgetRepresentation()
            self.assertIsNotNone(panel, moduleName)
            panel.setObjectName(f"PipelinePanel_{moduleName}")
            panel.setProperty("astroEmbedded", True)
            self.embeddedPanels[moduleName] = panel
        slicer.app.processEvents()

    def assertOneOfEach(self, when):
        """One parameters node per module (and one helper node of each kind),
        shared by the module panel and the embedded panel."""
        counts = {}
        for node in slicer.util.getNodesByClass("vtkMRMLNode"):
            className = node.GetClassName()
            if className.startswith("vtkMRMLAstro") and className.endswith("ParametersNode"):
                counts[className] = counts.get(className, 0) + 1
        self.assertEqual({className: count for className, count in counts.items() if count != 1}, {}, when)
        for name, className in (("MaskingROI", "vtkMRMLMarkupsROINode"), ("StatisticsROI", "vtkMRMLMarkupsROINode"),
                                ("ProfileChart", "vtkMRMLPlotChartNode")):
            self.assertLessEqual(len([node for node in slicer.util.getNodesByClass(className)
                                      if node.GetName().startswith(name)]), 1, f"{name} {when}")
        for moduleName, panel in self.embeddedPanels.items():
            embedded = slicer.util.findChildren(panel, "ParametersNodeComboBox")
            if not embedded:
                continue
            modulePanel = slicer.util.getModule(moduleName).widgetRepresentation()
            self.assertIs(embedded[0].currentNode(),
                          slicer.util.findChild(modulePanel, "ParametersNodeComboBox").currentNode(),
                          f"{moduleName} {when}: the two panels show other parameters")

    def test_CloseSceneAndRepeat(self):
        """File > Close Scene (Ctrl+W) after using every module, with the
        panels embedded in the Workbench as in SlicerAstroApp: nothing of
        SlicerAstro is left, every module has one parameters node shared by
        its two panels, and the same work done again gives the same scene
        (the modules observe the new scene)."""
        self.delayDisplay("Every module used")
        self.embedPanels()
        self.buildScene()
        self.useOtherModules()
        expected = self.sceneState()

        self.delayDisplay("Scene closed (Ctrl+W)")
        slicer.mrmlScene.Clear(False)
        for _ in range(20):
            slicer.app.processEvents()
        for className in ("vtkMRMLAstroVolumeNode", "vtkMRMLSegmentationNode", "vtkMRMLTableNode",
                          "vtkMRMLMarkupsNode"):
            # (the modules create their empty tables and markups again for
            # the new scene: nothing with data is left)
            left = [node.GetName() for node in slicer.util.getNodesByClass(className)
                    if not (node.IsA("vtkMRMLTableNode") and node.GetNumberOfRows() == 0) and
                    not (node.IsA("vtkMRMLMarkupsNode") and node.GetNumberOfDefinedControlPoints() == 0)]
            self.assertEqual(left, [], className)
        self.assertOneOfEach("after the close")

        self.delayDisplay("Same work again")
        self.tracked = []
        self.buildScene()
        self.useOtherModules()
        self.assertSameState(expected, self.sceneState(), "after close")
        self.assertOneOfEach("after the work done again")
        self.delayDisplay("Test passed")
