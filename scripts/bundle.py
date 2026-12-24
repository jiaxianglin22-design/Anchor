"""Read the frozen evidence files without writing into the repository."""

import shutil
import tempfile
import zipfile
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / "results"


def unpack(name, dest, prefix=""):
    """Extract only the selected regular files within an existing scratch directory."""
    folder = dest.resolve()
    with zipfile.ZipFile(RESULTS / (name + ".zip")) as src:
        for record in src.infolist():
            if record.is_dir() or not record.filename.startswith(prefix):
                continue
            if "\\" in record.filename or ":" in record.filename:
                raise ValueError(record.filename)
            path = (folder / record.filename).resolve()
            if not path.is_relative_to(folder):
                raise ValueError(record.filename)
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as out, src.open(record) as inp:
                shutil.copyfileobj(inp, out)


@contextmanager
def grid_logs():
    with tempfile.TemporaryDirectory() as work:
        prefix = "R9/grid/outputs/"
        unpack("raw", Path(work), prefix)
        yield Path(work) / prefix
