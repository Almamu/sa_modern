"""Shared interface for optional PDB and DWARF manifest backends."""
import os
import shutil
import subprocess
import tempfile


ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class DebugUnavailable(Exception):
    pass


class DebugModel:
    """Structured records returned by one debug-information reader.

    Type references are backend-local tokens.  The manifest writer assigns the
    file-local IDs only after all records have been collected and sorted.
    """

    def __init__(self, kind):
        self.kind = kind
        self.types = []
        self.functions = []
        self.globals = []
        self.vtables = []
        self.warnings = []
        self.complete = True
        self.symbols_added = 0

    def warn(self, message):
        self.warnings.append(message)
        self.complete = False


class Backend:
    def __init__(self, image, symbols, tool=None):
        self.image = image
        self.symbols = symbols
        self.tool = tool

    def run(self):
        raise NotImplementedError


def find_tool(name, explicit=None):
    """Find an LLVM tool without making it a mandatory build dependency."""
    if explicit:
        return explicit if os.path.isfile(explicit) else shutil.which(explicit)
    found = shutil.which(name)
    if found:
        return found
    candidate = os.path.join(ROOT, ".devenv", "profile", "bin", name)
    if os.path.isfile(candidate):
        return candidate
    if os.name == "nt":
        candidate = os.path.join(os.environ.get("ProgramFiles", r"C:\Program Files"), "LLVM", "bin", name + ".exe")
        if os.path.isfile(candidate):
            return candidate
    return None


def run_tool(tool, arguments):
    if not tool:
        raise DebugUnavailable("LLVM tool is not available")
    try:
        result = subprocess.run([tool] + list(arguments), capture_output=True, text=True, errors="replace")
    except OSError as error:
        raise DebugUnavailable(str(error))
    if result.returncode:
        detail = (result.stderr or result.stdout).strip().splitlines()
        raise DebugUnavailable(detail[-1] if detail else f"{os.path.basename(tool)} exited {result.returncode}")
    return result.stdout


def run_tool_lines(tool, arguments):
    """Yield a tool's stdout without holding a multi-gigabyte dump in memory."""
    if not tool:
        raise DebugUnavailable("LLVM tool is not available")
    try:
        with tempfile.TemporaryFile(mode="w+", encoding="utf-8", errors="replace") as errors:
            try:
                process = subprocess.Popen([tool] + list(arguments), stdout=subprocess.PIPE,
                                           stderr=errors, text=True, errors="replace")
            except OSError as error:
                raise DebugUnavailable(str(error))
            try:
                if process.stdout is not None:
                    for line in process.stdout:
                        yield line
                    process.stdout.close()
                returncode = process.wait()
                errors.seek(0)
                detail = errors.read().strip().splitlines()
                if returncode:
                    raise DebugUnavailable(detail[-1] if detail else
                                           f"{os.path.basename(tool)} exited {returncode}")
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait()
    except OSError as error:
        raise DebugUnavailable(str(error))


def default_stem(path):
    return path[:-4] if path.lower().endswith(".exe") else path


def load_debug(image, symbols, pdb=None, dwarf=None, dsym=None, no_debug=False,
               pdb_tool=None, dwarf_tool=None):
    """Run the appropriate optional backend and return its DebugModel.

    A missing reader or debug file is a degradation, not a reason to invent a
    layout.  The returned model always has kind=none when no reader ran.
    """
    if no_debug:
        model = DebugModel("none")
        model.complete = False
        model.warn("debug information was disabled")
        return model
    if image.format == "PE":
        pdb = pdb or default_stem(image_path(image)) + ".pdb"
        if not pdb or not os.path.isfile(pdb):
            model = DebugModel("none")
            model.complete = False
            model.warn(f"no {pdb or 'PDB'}, the executable's debug information")
            return model
        from game_manifest_pdb import PDBBackend
        backend = PDBBackend(image, symbols, find_tool("llvm-pdbutil", pdb_tool))
        try:
            return backend.run(pdb)
        except DebugUnavailable as error:
            model = DebugModel("none")
            model.complete = False
            model.warn(f"PDB reader unavailable: {error}")
            return model
        except Exception as error:
            model = DebugModel("none")
            model.complete = False
            model.warn(f"PDB reader failed: {type(error).__name__}: {error}")
            return model
    debug = dsym or dwarf
    if not debug:
        debug = image_path(image)
    if not os.path.exists(debug):
        model = DebugModel("none")
        model.complete = False
        model.warn(f"no {debug}, the executable's debug information")
        return model
    from game_manifest_dwarf import DWARFBackend
    tool = find_tool("llvm-dwarfdump", dwarf_tool)
    if not tool and not dwarf_tool:
        tool = find_tool("dwarfdump")
    backend = DWARFBackend(image, symbols, tool)
    try:
        return backend.run(debug)
    except DebugUnavailable as error:
        model = DebugModel("none")
        model.complete = False
        model.warn(f"DWARF reader unavailable: {error}")
        return model
    except Exception as error:
        model = DebugModel("none")
        model.complete = False
        model.warn(f"DWARF reader failed: {type(error).__name__}: {error}")
        return model


def image_path(image):
    # Image deliberately keeps the bytes rather than a host path.  The caller
    # replaces this with the actual path through `path` below when available.
    return getattr(image, "path", "")
