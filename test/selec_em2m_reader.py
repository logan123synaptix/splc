
import serial
import struct
import time
import json


# ============================================================
# CONFIGURATION
# ============================================================

SERIAL_PORT = "COM35"
BAUDRATE = 9600
SLAVE_ID = 1

SERIAL_TIMEOUT = 1.0
READ_INTERVAL = 1.0

# Modbus RTU: 8N1
BYTESIZE = serial.EIGHTBITS
PARITY = serial.PARITY_NONE
STOPBITS = serial.STOPBITS_ONE

# Selec EM2M register configuration
START_ADDRESS = 2
REGISTER_QUANTITY = 24


# ============================================================
# MODBUS CRC16
# ============================================================

def modbus_crc16(data):
    crc = 0xFFFF

    for byte in data:
        crc ^= byte

        for _ in range(8):
            if crc & 0x0001:
                crc = (crc >> 1) ^ 0xA001
            else:
                crc >>= 1

    return crc


# ============================================================
# READ EXACT NUMBER OF BYTES
# ============================================================

def read_exact(ser, length):
    data = bytearray()
    start_time = time.monotonic()

    while len(data) < length:

        chunk = ser.read(length - len(data))

        if chunk:
            data.extend(chunk)

        if time.monotonic() - start_time > SERIAL_TIMEOUT:
            raise TimeoutError(
                f"Timeout: received {len(data)}/{length} bytes"
            )

    return data


# ============================================================
# MODBUS FC04 - READ INPUT REGISTERS
# ============================================================

def read_input_registers(ser, slave_id, start_address, quantity):

    request = bytearray([
        slave_id,
        0x04,
        (start_address >> 8) & 0xFF,
        start_address & 0xFF,
        (quantity >> 8) & 0xFF,
        quantity & 0xFF
    ])

    crc = modbus_crc16(request)

    # CRC low byte first
    request.append(crc & 0xFF)
    request.append((crc >> 8) & 0xFF)

    ser.reset_input_buffer()

    ser.write(request)
    ser.flush()

    # Read response header
    header = read_exact(ser, 3)

    if header[0] != slave_id:
        raise ValueError(
            f"Wrong Slave ID: {header[0]}"
        )

    # Modbus exception response
    if header[1] & 0x80:
        tail = read_exact(ser, 2)
        response = header + tail

        received_crc = response[-2] | (response[-1] << 8)
        calculated_crc = modbus_crc16(response[:-2])

        if received_crc != calculated_crc:
            raise ValueError("CRC error in exception response")

        raise RuntimeError(
            f"Modbus exception: 0x{header[2]:02X}"
        )

    if header[1] != 0x04:
        raise ValueError(
            f"Wrong Function Code: 0x{header[1]:02X}"
        )

    byte_count = header[2]

    if byte_count != quantity * 2:
        raise ValueError(
            f"Wrong byte count: {byte_count}"
        )

    # Read data + CRC
    tail = read_exact(ser, byte_count + 2)
    response = header + tail

    # Verify CRC
    received_crc = response[-2] | (response[-1] << 8)
    calculated_crc = modbus_crc16(response[:-2])

    if received_crc != calculated_crc:
        raise ValueError(
            f"CRC error: RX=0x{received_crc:04X}, "
            f"CALC=0x{calculated_crc:04X}"
        )

    # Extract 16-bit registers
    registers = []

    for i in range(3, 3 + byte_count, 2):
        value = (response[i] << 8) | response[i + 1]
        registers.append(value)

    return registers


# ============================================================
# FLOAT32 WORD SWAPPED
# ============================================================

def decode_float_swapped(registers, index):

    low_word = registers[index]
    high_word = registers[index + 1]

    raw_bytes = struct.pack(
        ">HH",
        high_word,
        low_word
    )

    return struct.unpack(">f", raw_bytes)[0]


# ============================================================
# READ SELEC EM2M
# ============================================================

def read_meter(ser):

    registers = read_input_registers(
        ser=ser,
        slave_id=SLAVE_ID,
        start_address=START_ADDRESS,
        quantity=REGISTER_QUANTITY
    )

    # Register offset 2 is index 0
    #
    # 30002: Import Active Energy -> index 0
    # 30014: Active Power         -> index 12
    # 30016: Reactive Power       -> index 14
    # 30018: Apparent Power       -> index 16
    # 30020: Voltage              -> index 18
    # 30022: Current              -> index 20
    # 30024: Power Factor         -> index 22

    energy_import = decode_float_swapped(registers, 0)
    active_power_kw = decode_float_swapped(registers, 12)
    reactive_power = decode_float_swapped(registers, 14)
    apparent_power = decode_float_swapped(registers, 16)
    voltage = decode_float_swapped(registers, 18)
    current = decode_float_swapped(registers, 20)
    power_factor = decode_float_swapped(registers, 22)

    # Convert active power from kW to W
    active_power_w = active_power_kw * 1000.0

    data = {
        "voltage": {
            "l1": round(voltage, 2)
        },
        "current": {
            "l1": round(current, 3)
        },
        "active_power": {
            "total": round(active_power_w, 2)
        },
        "power_factor": round(power_factor, 3),
        "energy_import": round(energy_import, 3)
    }

    return data


# ============================================================
# MAIN
# ============================================================

def main():

    print("=" * 65)
    print("       SELEC EM2M-1P-C-100A-CE MODBUS RTU")
    print("=" * 65)

    print(f"COM PORT       : {SERIAL_PORT}")
    print(f"BAUDRATE       : {BAUDRATE}")
    print(f"SLAVE ID       : {SLAVE_ID}")
    print("FORMAT         : 8N1")
    print("FUNCTION CODE  : 04")
    print(f"START ADDRESS  : {START_ADDRESS}")
    print(f"QUANTITY       : {REGISTER_QUANTITY}")
    print("=" * 65)

    try:

        with serial.Serial(
            port=SERIAL_PORT,
            baudrate=BAUDRATE,
            bytesize=BYTESIZE,
            parity=PARITY,
            stopbits=STOPBITS,
            timeout=0.2
        ) as ser:

            print("\nUSB-RS485 connected.")
            print("Start reading meter...\n")

            while True:

                try:

                    data = read_meter(ser)

                    print(
                        json.dumps(
                            data,
                            indent=4,
                            ensure_ascii=False
                        )
                    )

                    print("-" * 65)

                except Exception as error:
                    print(f"Read error: {error}")

                time.sleep(READ_INTERVAL)

    except serial.SerialException as error:
        print(f"Serial port error: {error}")

    except KeyboardInterrupt:
        print("\nStopped by user.")


if __name__ == "__main__":
    main()
