"""Keep PDF navigation relative and remove machine-specific file URLs."""
import os
import hashlib
import re
from pathlib import Path
from urllib.parse import unquote, urlparse

from pypdf import PdfReader, PdfWriter
from pypdf.generic import NameObject, TextStringObject


def main():
    root = Path(__file__).resolve().parent.parent
    target = root / "docs/PROJECT_GUIDE.pdf"
    reader = PdfReader(target)
    writer = PdfWriter()
    writer.clone_document_from_reader(reader)
    for page in writer.pages:
        for annotation in page.get("/Annots", []):
            action = annotation.get_object().get("/A")
            if action and str(action.get("/URI", "")).startswith("file:///"):
                local = Path(unquote(urlparse(str(action["/URI"])).path).lstrip("/"))
                if not local.resolve().is_relative_to(root):
                    raise ValueError("PDF contains a file link outside the project")
                relative = Path(os.path.relpath(local, target.parent)).as_posix()
                action[NameObject("/URI")] = TextStringObject(relative)
    source_hash = hashlib.sha256((root / "docs/PROJECT_GUIDE.md").read_bytes()).hexdigest()
    title = re.search(r"^#\s+(.+)$", (root / "docs/PROJECT_GUIDE.md").read_text(encoding="utf-8"), re.MULTILINE).group(1)
    writer.add_metadata({"/Title": title, "/SourceSHA256": source_hash})
    with target.open("wb") as output:
        writer.write(output)
    print("PDF navigation uses portable relative links")


if __name__ == "__main__":
    main()
