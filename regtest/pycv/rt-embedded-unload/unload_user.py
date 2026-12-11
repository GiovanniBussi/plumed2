def initialize(action):
    assert action.getStep() == 0
    return {}


def calculate(action):
    return action.argument(0)
