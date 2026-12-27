"""Run with Unreal's PythonScript commandlet after gathering ProjectAcoustics."""

import json
from pathlib import Path
import re

import unreal


TARGET = Path(__file__).resolve().parents[1] / "Content/Localization/ProjectAcoustics"


def catalog(language):
    # Unreal's PO exporter writes a single quoted line per field.
    po = (TARGET / language / "ProjectAcoustics.po").read_text(encoding="utf-8-sig")
    entries = {}
    for fields in re.findall(r"^msgctxt (.+)\nmsgid (.+)\nmsgstr (.+)$", po, re.MULTILINE):
        context, source, translation = map(json.loads, fields)
        assert context not in entries, context
        entries[context] = (source, translation)
    assert entries and len(entries) == po.count("\nmsgctxt "), language
    return entries


def check_language(language, native):
    entries = catalog(language)
    assert entries.keys() == native.keys(), f"{language} has missing or obsolete entries"
    unreal.InternationalizationLibrary.set_current_language(language, False)
    assert unreal.InternationalizationLibrary.get_current_language() == language
    for context, (source, translation) in entries.items():
        assert source == native[context][0] and translation, (language, context)
        assert set(re.findall(r"\{\w+\}", source)) == set(re.findall(r"\{\w+\}", translation)), context
        namespace, key = context.split(",", 1)
        actual = str(unreal.NSLOCTEXT(namespace, key, source))
        assert actual == translation, (language, context, actual, translation)

    # Pass a formatted progress message through the same reflected field used by the bake UI.
    status = unreal.AzureCallStatus()
    source, expected = entries["ProjectAcousticsAzure,Running"]
    status.message = unreal.NSLOCTEXT("ProjectAcousticsAzure", "Running", source).format(3, 7)
    assert str(status.message) == expected.format(3, 7), language
    source, expected = entries["ProjectAcousticsAzure,Failures"]
    previous = str(status.message)
    status.message = unreal.NSLOCTEXT("ProjectAcousticsAzure", "Failures", source).format(status.message, 1)
    assert str(status.message) == expected.format(previous, 1), language
    unreal.log(f"Project Acoustics verified {len(entries)} entries for {language}")


original_language = unreal.InternationalizationLibrary.get_current_language()
unreal.log(f"Project Acoustics initial language is {original_language}")
try:
    english = catalog("en")
    for culture in ("ja", "ko", "zh-Hans", "zh-Hant", "en"):
        check_language(culture, english)
finally:
    unreal.InternationalizationLibrary.set_current_language(original_language, False)
