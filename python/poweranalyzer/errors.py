class PowerAnalyzerError(Exception):
    """Base of every error of this package."""


class LinkError(PowerAnalyzerError):
    """No connection, or no answer."""


class UnitError(PowerAnalyzerError):
    """The unit refused. The message holds its own words."""

    def __init__(self, line, answer):
        super().__init__("%s: %s" % (line, answer))
        self.line, self.answer = line, answer


class RecordingError(PowerAnalyzerError):
    """The recording cannot give this figure."""
