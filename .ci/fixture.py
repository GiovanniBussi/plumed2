import plumedCommunications

def init(_):
    return {"Value": plumedCommunications.defaults.COMPONENT}

def calculate(action):
    return action.argument(0), [1.0]
