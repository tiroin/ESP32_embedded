#py E:\ESP32_embedded\book-esp32c3-iot-projects-main\test_case\tcp_socket\client.py

import socket

ESP32_IP = "172.20.10.2"
PORT = 8888

s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
s.settimeout(5)

try:
    s.connect((ESP32_IP, PORT))
    print("Connected to ESP32!")

    while True:
        cmd = input("Nhap ON/OFF (EXIT de thoat): ").strip().upper()

        if cmd == "EXIT":
            break

        if cmd not in ["ON", "OFF"]:
            print("Chi nhap ON hoac OFF")
            continue

        s.sendall(cmd.encode())
        print("Da gui:", cmd)

except socket.timeout:
    print("Connection timeout!")

except ConnectionError as e:
    print("Connection error:", e)

finally:
    s.close()
    print("Socket closed")
