#!/usr/bin/env python3
"""Make the MSI: the runtime and the install assistant, which then builds the game from the
player's disc. package.py calls this. It uses only Windows Installer through Python's msilib,
which Python 3.13 no longer has.

It installs for one user, without administrator rights. Updating keeps what the assistant built;
removing takes that away too, but not the saves, settings and mods.
"""

import os
from pathlib import Path
import uuid
import warnings

NAME = "Metal Gear Acid 2"
PUBLISHER = "Metal Gear Acid 2 Recomp"
# These stay the same for every version, so that Windows sees an update as one.
UPGRADE_CODE = "{8D0C3C51-52B2-4C3F-9C1B-6B1C3B6A2F10}"
COMPONENTS = uuid.UUID("4b1f4f0e-8f5d-4d53-9a3a-0a5d7c1f2e77")
BUILT = ("mga2_game.dll", "mga2_image.bin", "iso-path.txt", "iso-check.txt", "install-log.txt",
         "log.txt")
SHORTCUT = f"MGACID2|{NAME}.lnk"
NO_ELEVATION = 8
SAME_VERSION_TOO = 512


def component_code(name):
    return "{" + str(uuid.uuid5(COMPONENTS, name.lower())).upper() + "}"


def make_msi(output, files, version, assistant, name_of_version=None):
    """files: the path of each file by its name in the game's folder, with / between folders."""
    if len(version.split(".")) != 3 or not all(part.isdigit() for part in version.split(".")):
        raise ValueError(f"an MSI version is three numbers, not {version!r}")
    # Only Python for Windows has msilib. Everything else here also works without it.
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", DeprecationWarning)
        import msilib
        import msilib.schema
        import msilib.sequence
    partial = Path(output).with_name(Path(output).name + ".partial")
    db = msilib.init_database(
        str(partial), msilib.schema, NAME, msilib.gen_uuid(), version, PUBLISHER)
    # Without dialogs of its own, the installer shows Windows' plain progress window.
    for name in msilib.sequence.tables:
        if not name.endswith("UISequence"):
            msilib.add_data(db, name, getattr(msilib.sequence, name))
    info = db.GetSummaryInformation(5)
    info.SetProperty(msilib.PID_TEMPLATE, "x64;1033")
    info.SetProperty(msilib.PID_WORDCOUNT, 2 | NO_ELEVATION)
    info.SetProperty(msilib.PID_APPNAME, PUBLISHER)
    info.Persist()
    del info        # it holds the file open
    msilib.add_data(db, "Property", [
        ("UpgradeCode", UPGRADE_CODE),
        ("MSIINSTALLPERUSER", "1"),
        ("REINSTALLMODE", "amus"),          # files without a version are replaced as well
        ("ARPNOMODIFY", "1"),
        ("ARPCOMMENTS", f"Version {name_of_version or version}"),
        ("SecureCustomProperties", "OLDER;NEWER"),
    ])
    msilib.add_data(db, "Upgrade", [
        # Two packs can share a version: without this Windows would keep both.
        (UPGRADE_CODE, None, version, None, SAME_VERSION_TOO, None, "OLDER"),
        (UPGRADE_CODE, version, None, None, 2, None, "NEWER"),
    ])
    msilib.add_data(db, "LaunchCondition", [("NOT NEWER", "A newer version is already installed.")])

    folders = {"": "INSTALLDIR"}
    rows = [
        ("TARGETDIR", None, "SourceDir"),
        ("LocalAppDataFolder", "TARGETDIR", "."),
        ("ProgramMenuFolder", "TARGETDIR", "."),
        ("Programs", "LocalAppDataFolder", "Programs"),
        ("INSTALLDIR", "Programs", f"MGACID2|{NAME}"),
    ]
    feature = msilib.Feature(db, "Game", NAME, NAME, 1, directory="INSTALLDIR")
    cab = msilib.CAB("game")
    for number, (name, source) in enumerate(sorted(files.items())):
        folder, _, leaf = name.rpartition("/")
        path = ""
        for part in folder.split("/") if folder else []:
            parent, path = path, f"{path}/{part}".lstrip("/")
            if path not in folders:
                folders[path] = f"D{len(folders)}"
                rows.append((folders[path], folders[parent], f"D{len(folders)}|{part}"))
        key, component = f"F{number}", f"C{number}"
        sequence, _ = cab.append(str(source), leaf, key)
        msilib.add_data(db, "Component", [
            (component, component_code(name), folders[folder], 256, None, key)])
        msilib.add_data(db, "FeatureComponents", [(feature.id, component)])
        msilib.add_data(db, "File", [
            (key, component, f"F{number}.{leaf.rpartition('.')[2][:3]}|{leaf}",
             os.stat(source).st_size, None, None, 512, sequence)])
        if name == "mga2.exe":
            msilib.add_data(db, "Shortcut", [
                ("Start", "ProgramMenuFolder", f"MGACID2|{NAME}", component, f"[#{key}]",
                 None, None, None, None, None, None, "INSTALLDIR")])
            msilib.add_data(db, "RemoveFile", [
                (f"Built{index}", component, f"B{index}.{built.rpartition('.')[2]}|{built}",
                 "INSTALLDIR", 2) for index, built in enumerate(BUILT)])
            # The assistant puts this one on the desktop, if the player wants it.
            msilib.add_data(db, "RemoveFile", [
                ("Desktop", component, SHORTCUT, "DesktopFolder", 2)])
        if name == assistant:
            # Runs beside the installer, once everything is in place: 18 is a program that was
            # installed, 64 + 128 do not wait for it.
            msilib.add_data(db, "CustomAction", [("RunAssistant", 18 | 64 | 128, key, None)])
    msilib.add_data(db, "Directory", rows)
    # The old version is removed at 6700, after the new files are in: what both have then stays,
    # built files included.
    msilib.add_data(db, "InstallExecuteSequence", [
        ("RunAssistant", "NOT REMOVE", 6701),
    ])
    cab.commit(db)
    db.Commit()
    db.Close()
    os.replace(partial, output)
