"""把 docs/项目说明.md 转成 docs/项目说明.docx(带图片与表格)。

只支持本项目文档用到的 Markdown 子集:标题、段落、无序列表、表格、
代码块、图片、行内 **加粗**。
"""
import os
import re
import tempfile

from docx import Document
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml.ns import qn
from docx.shared import Inches, Pt, RGBColor
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "docs", "项目说明.md")
TARGET = os.path.join(ROOT, "docs", "项目说明.docx")

CJK_FONT = "Microsoft YaHei"
CODE_FONT = "Consolas"


def set_cjk(run, font_name=CJK_FONT):
    run.font.name = font_name
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = rpr.makeelement(qn("w:rFonts"), {})
        rpr.append(rfonts)
    rfonts.set(qn("w:eastAsia"), font_name)


def add_runs(paragraph, text, size=None, bold=False, font=None):
    """处理行内 **加粗** 与 `行内代码`。"""
    parts = re.split(r"(\*\*.+?\*\*|`[^`]+`)", text)
    for part in parts:
        if not part:
            continue
        if part.startswith("**") and part.endswith("**") and len(part) > 4:
            run = paragraph.add_run(part[2:-2])
            run.bold = True
            if size:
                run.font.size = size
            set_cjk(run, font or CJK_FONT)
        elif part.startswith("`") and part.endswith("`") and len(part) > 2:
            run = paragraph.add_run(part[1:-1])
            run.font.name = CODE_FONT
            run.font.size = Pt(9.5)
            if bold:
                run.bold = True
        else:
            run = paragraph.add_run(part)
            run.bold = bold
            if size:
                run.font.size = size
            set_cjk(run, font or CJK_FONT)


def flush_table(doc, rows):
    if not rows:
        return
    cols = len(rows[0])
    table = doc.add_table(rows=len(rows), cols=cols)
    table.style = "Table Grid"
    table.alignment = WD_TABLE_ALIGNMENT.CENTER

    for r, row in enumerate(rows):
        for c, cell_text in enumerate(row):
            cell = table.cell(r, c)
            cell.text = ""
            paragraph = cell.paragraphs[0]
            add_runs(paragraph, cell_text, size=Pt(9), bold=(r == 0))
    doc.add_paragraph()


def main():
    with open(SOURCE, encoding="utf-8") as handle:
        lines = handle.read().splitlines()

    doc = Document()

    normal = doc.styles["Normal"]
    normal.font.name = CJK_FONT
    normal.font.size = Pt(10.5)
    normal.element.rPr.rFonts.set(qn("w:eastAsia"), CJK_FONT)

    for section in doc.sections:
        section.left_margin = Inches(1.0)
        section.right_margin = Inches(1.0)

    table_buffer = []
    in_code = False
    code_buffer = []
    caption_next = False
    i = 0

    def flush_code():
        nonlocal code_buffer
        if not code_buffer:
            return
        paragraph = doc.add_paragraph()
        paragraph.paragraph_format.space_after = Pt(6)
        for idx, code_line in enumerate(code_buffer):
            run = paragraph.add_run(code_line)
            run.font.name = CODE_FONT
            run.font.size = Pt(9)
            if idx != len(code_buffer) - 1:
                run.add_break()
        code_buffer = []

    while i < len(lines):
        raw = lines[i]
        line = raw.rstrip()
        stripped = line.strip()

        # 代码块
        if stripped.startswith("```"):
            if in_code:
                flush_code()
                in_code = False
            else:
                flush_table(doc, table_buffer)
                table_buffer = []
                in_code = True
            i += 1
            continue
        if in_code:
            code_buffer.append(raw)
            i += 1
            continue

        # 表格
        if stripped.startswith("|"):
            cells = [cell.strip() for cell in stripped.strip("|").split("|")]
            if all(re.fullmatch(r":?-{2,}:?", cell) for cell in cells if cell):
                i += 1
                continue
            table_buffer.append(cells)
            i += 1
            continue
        else:
            flush_table(doc, table_buffer)
            table_buffer = []

        if not stripped:
            i += 1
            continue

        # 图片
        image_match = re.fullmatch(r"!\[(.*?)\]\((.*?)\)", stripped)
        if image_match:
            alt, path = image_match.group(1), image_match.group(2)
            image_path = os.path.join(ROOT, path.replace("/", os.sep))

            # 截图若还是 PNG(带大量颗粒噪点、体积大),嵌入前转成 JPEG;
            # 已经是 JPEG 的则直接使用,避免重复有损编码。
            # 注意写到工作区内,系统临时目录在沙箱下不可写
            if image_path.lower().endswith(".png"):
                tmp_dir = os.path.join(ROOT, "build", "docimg")
                os.makedirs(tmp_dir, exist_ok=True)
                jpg_path = os.path.join(
                    tmp_dir, os.path.splitext(os.path.basename(image_path))[0] + ".jpg")
                with Image.open(image_path) as image:
                    image.convert("RGB").save(jpg_path, "JPEG", quality=88, optimize=True)
            else:
                jpg_path = image_path

            doc.add_picture(jpg_path, width=Inches(6.0))
            doc.paragraphs[-1].alignment = WD_ALIGN_PARAGRAPH.CENTER

            caption = doc.add_paragraph()
            caption.alignment = WD_ALIGN_PARAGRAPH.CENTER
            run = caption.add_run(alt)
            run.italic = True
            run.font.size = Pt(9)
            run.font.color.rgb = RGBColor(0x55, 0x55, 0x55)
            set_cjk(run)
            doc.add_paragraph()

            # 跳过紧跟在图片后面的那一行重复说明
            caption_next = True
            i += 1
            while i < len(lines) and not lines[i].strip():
                i += 1
            if i < len(lines) and lines[i].strip().startswith("图 "):
                i += 1
            continue

        # 标题
        if stripped.startswith("### "):
            paragraph = doc.add_heading(level=2)
            add_runs(paragraph, stripped[4:], size=Pt(12), bold=True)
        elif stripped.startswith("## "):
            paragraph = doc.add_heading(level=1)
            add_runs(paragraph, stripped[3:], size=Pt(14), bold=True)
        elif stripped.startswith("# "):
            paragraph = doc.add_heading(level=0)
            add_runs(paragraph, stripped[2:], size=Pt(20), bold=True)
        # 列表
        elif stripped.startswith("- "):
            paragraph = doc.add_paragraph(style="List Bullet")
            add_runs(paragraph, stripped[2:])
        elif re.match(r"^\d+\.\s", stripped):
            paragraph = doc.add_paragraph(style="List Number")
            add_runs(paragraph, re.sub(r"^\d+\.\s", "", stripped))
        # 普通段落
        else:
            paragraph = doc.add_paragraph()
            add_runs(paragraph, stripped)
            paragraph.paragraph_format.space_after = Pt(6)

        caption_next = False
        i += 1

    flush_table(doc, table_buffer)
    flush_code()

    doc.save(TARGET)
    print("saved:", TARGET)


if __name__ == "__main__":
    main()
