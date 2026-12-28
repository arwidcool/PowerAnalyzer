"""Fixture `pa`: a unit for one test, its output off after it.

    def test_sleep_current(pa):
        pa.voltage = 3.3
        pa.on()
        assert pa.record(5).mean_current < 5e-6

Address: --pa-unit or PA_UNIT."""
import os

import pytest

from .unit import Unit


def pytest_addoption(parser):
    group = parser.getgroup("poweranalyzer")
    group.addoption("--pa-unit", default=None, help="Address of the PowerAnalyzer. Else PA_UNIT.")


def _address(config):
    return config.getoption("--pa-unit") or os.environ.get("PA_UNIT")


def _connect(address):
    # "address:port:stream port" is for the stand-in of the tests
    parts = address.split(":")
    if len(parts) == 3:
        return Unit(parts[0], int(parts[1]), int(parts[2]))
    return Unit(address)


@pytest.fixture
def pa(request):
    address = _address(request.config)
    if not address:
        pytest.skip("No unit: give --pa-unit or set PA_UNIT.")
    unit = _connect(address)
    try:
        if unit.output:
            # Not ours: someone else runs it. Left as it is.
            pytest.fail("The output is already on. Switch it off first.", pytrace=False)
        try:
            yield unit
        finally:
            unit.off()
    finally:
        unit.close()
