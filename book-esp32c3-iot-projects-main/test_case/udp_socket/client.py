#py E:\ESP32_embedded\book-esp32c3-iot-projects-main\test_case\udp_socket\client.py
import socket

ESP32_IP = "172.20.10.2"
PORT = 8888

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

while True:
    cmd = input("Nhap ON/OFF: ").strip().upper()

    if cmd not in ["ON", "OFF"]:
        print("Chi nhap ON hoac OFF")
        continue

    s.sendto(cmd.encode(), (ESP32_IP, PORT))

s.close()

