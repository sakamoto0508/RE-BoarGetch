import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Content" / "Python"))
from project_doctor import assets, motion, niagara, report, sections  # noqa: E402


class ReportTest(unittest.TestCase):
    def setUp(self):
        still = [(0.0, 0.0, 0.0, 1.0)] * 5
        times = [i / 30 for i in range(5)]
        self.sections = [
            sections.from_assets([assets.Asset("/Game/A", "Blueprint")], [assets.CodeReference("A.cpp", 1, "/Game/<x>")]),
            sections.from_motions([motion.Motion("A_Idle", times, {"spine": still}, {}, [(0, 0, 0)] * 5)], ["A_Bad: 読めない"]),
            sections.from_niagara([niagara.System("NS_Empty", "/Game/NS_Empty")])]

    def test_text(self):
        text = report.to_text("P", self.sections)
        for part in ("エラー 2件 / 警告 0件", "## アセット参照", "## モーション", "## Niagara", "検査できませんでした: A_Bad: 読めない"):
            self.assertIn(part, text)

    def test_html_is_escaped(self):
        page = report.to_html("<P>", self.sections)
        self.assertIn("/Game/&lt;x&gt;", page)
        self.assertNotIn("<P>", page)

    def test_every_asset_category_has_note(self):
        source = (Path(assets.__file__)).read_text(encoding="utf-8")
        for category in sections._ASSET_NOTES:
            self.assertIn(f'"{category}"', source)


if __name__ == "__main__":
    unittest.main()
