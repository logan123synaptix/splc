import sys
import paho.mqtt.client as mqtt

cid = sys.argv[1]
host = sys.argv[2] if len(sys.argv) > 2 else "broker.hivemq.com"

def on_connect(client, userdata, flags, reason_code, properties=None):
    print(f"len={len(cid)}  CONNACK: {reason_code}")
    client.disconnect()

c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=cid, protocol=mqtt.MQTTv311)
c.on_connect = on_connect
try:
    c.connect(host, 1883, 10)
    c.loop_forever()
except Exception as e:
    print(f"len={len(cid)}  FAILED: {e!r}")