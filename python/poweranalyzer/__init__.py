"""PowerAnalyzer from Python, over the network. No app needed.

    import poweranalyzer
    with poweranalyzer.connect("192.168.1.50") as pa:
        with pa.powered(3.3, current_limit=0.1):
            rec = pa.record(5)
    print(rec.mean_current, rec.charge)
"""
from .errors import LinkError, PowerAnalyzerError, RecordingError, UnitError
from .recording import Recording
from .unit import Unit, connect

load = Recording.load
__version__ = "0.1.0"
__all__ = ["connect", "load", "Unit", "Recording", "PowerAnalyzerError", "LinkError", "UnitError", "RecordingError"]
