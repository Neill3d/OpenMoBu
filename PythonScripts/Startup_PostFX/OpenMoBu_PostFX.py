#########################################################
##
## Adds "OpenMoBu > AA LensCandy..." to the MotionBuilder main menu
##
## Startup script for the aa_postfx package (lens effects for the Post Processing plugin).
## Keep the aa_postfx folder next to this file and add this folder
## to the MOTIONBUILDER_PYTHON_STARTUP environment variable.
##
## Requires MotionBuilder 2025+ (PySide6) and the manager_PostProcessing plugin,
## without them the menu is not added.
##
#########################################################

import ctypes
import importlib.util
import os
import sys
import traceback

from pyfbsdk import FBMenuManager, FBMessageBox, FBSystem

MENU_NAME = "OpenMoBu"
ITEM_NAME = "AA LensCandy..."
ITEM_ID = 5501
PLUGIN_NAME = "manager_PostProcessing.dll"


def findPackageFolder():
    """A python startup folder that contains the aa_postfx package"""
    for lPath in FBSystem().GetPythonStartupPath():
        if os.path.isfile(os.path.join(lPath, "aa_postfx", "LensCandy.py")):
            return lPath
    return None


def isPluginLoaded():
    lGetModuleHandle = ctypes.WinDLL("kernel32").GetModuleHandleW
    lGetModuleHandle.argtypes = [ctypes.c_wchar_p]
    lGetModuleHandle.restype = ctypes.c_void_p
    return bool(lGetModuleHandle(PLUGIN_NAME))


def onMenuActivate(pControl, pEvent):
    if pEvent.Id != ITEM_ID:
        return
    try:
        from aa_postfx import LensCandy
        LensCandy.show()
    except Exception:
        traceback.print_exc()
        FBMessageBox("AA LensCandy", traceback.format_exc(), "OK")


def addMenu():
    if importlib.util.find_spec("PySide6") is None:
        print("OpenMoBu PostFX: MotionBuilder 2025 or later is required, the menu is not added")
        return
    if not isPluginLoaded():
        print("OpenMoBu PostFX: %s is not loaded, the menu is not added" % PLUGIN_NAME)
        return

    lFolder = findPackageFolder()
    if lFolder is None:
        print("OpenMoBu PostFX: the aa_postfx folder is not found, the menu is not added")
        return
    if lFolder not in sys.path:
        sys.path.append(lFolder)

    lManager = FBMenuManager()
    lMenu = lManager.GetMenu(MENU_NAME)
    if lMenu is None:
        lManager.InsertLast(None, MENU_NAME)
        lMenu = lManager.GetMenu(MENU_NAME)

    # the folder could be on the startup path twice
    if lMenu.GetItem(ITEM_ID) is None:
        lMenu.InsertLast(ITEM_NAME, ITEM_ID)
        lMenu.OnMenuActivate.Add(onMenuActivate)


addMenu()
