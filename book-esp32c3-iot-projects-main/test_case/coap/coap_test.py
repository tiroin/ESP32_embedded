#py E:\ESP32_embedded\book-esp32c3-iot-projects-main\test_case\coap\coap_test.py
import asyncio
from aiocoap import *

ESP32_IP = "172.20.10.2"
URI = f"coap://{ESP32_IP}/light"


async def send_request(protocol, command):
    if command == "ON":
        request = Message(
            code=PUT,
            uri=URI,
            payload=b"ON"
        )

    elif command == "OFF":
        request = Message(
            code=PUT,
            uri=URI,
            payload=b"OFF"
        )

    elif command == "GET":
        request = Message(
            code=GET,
            uri=URI
        )

    else:
        print("Lenh khong hop le!")
        return

    try:
        response = await protocol.request(request).response

        print()
        print("Response code:", response.code)

        if response.payload:
            print("Response:", response.payload.decode())
        else:
            print("Response: <empty>")

        print()

    except Exception as e:
        print("CoAP error:", e)


async def main():
    print("================================")
    print("     ESP32 CoAP Light Control")
    print("================================")
    print("ESP32:", ESP32_IP)
    print("URI  :", URI)
    print()

    protocol = await Context.create_client_context()

    try:
        while True:

            print("--------------------------------")
            print("1. ON")
            print("2. OFF")
            print("3. GET STATUS")
            print("4. EXIT")
            print("--------------------------------")

            choice = input("Nhap lua chon: ").strip()

            if choice == "1":

                await send_request(protocol, "ON")

            elif choice == "2":

                await send_request(protocol, "OFF")

            elif choice == "3":

                await send_request(protocol, "GET")

            elif choice == "4":

                print("Exit.")
                break

            else:

                print("Lua chon khong hop le!")

    finally:

        await protocol.shutdown()


if __name__ == "__main__":
    asyncio.run(main())