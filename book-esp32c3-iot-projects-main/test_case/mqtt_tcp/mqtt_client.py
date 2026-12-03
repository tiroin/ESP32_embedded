#py E:\ESP32_embedded\book-esp32c3-iot-projects-main\test_case\mqtt_tcp\mqtt_client.py

import paho.mqtt.client as mqtt

BROKER = "172.20.10.3"
PORT = 1883
TOPIC = "esp32/light"

client = mqtt.Client()

client.connect(BROKER, PORT, 60)

print("Connected to MQTT Broker")
print()

print("1. RED")
print("2. GREEN")
print("3. BLUE")
print("4. WHITE")
print("5. BREATH")
print("6. BLINK")
print("7. OFF")
print("8. EXIT")

while True:
    choice = input("Chọn: ")

    if choice == "1":
        client.publish(TOPIC, "RED")
        print("Đã gửi: RED")

    elif choice == "2":
        client.publish(TOPIC, "GREEN")
        print("Đã gửi: GREEN")

    elif choice == "3":
        client.publish(TOPIC, "BLUE")
        print("Đã gửi: BLUE")

    elif choice == "4":
        client.publish(TOPIC, "WHITE")
        print("Đã gửi: WHITE")

    elif choice == "5":
        client.publish(TOPIC, "BREATH")
        print("Đã gửi: BREATH")

    elif choice == "6":
        client.publish(TOPIC, "BLINK")
        print("Đã gửi: BLINK")

    elif choice == "7":
        client.publish(TOPIC, "OFF")
        print("Đã gửi: OFF")

    elif choice == "8":
        break

    else:
        print("Sai lựa chọn")

client.disconnect()



#taskkill /PID 21588 /F
#netstat -ano | findstr :1883
#notepad "C:\Program Files\mosquitto\mosquitto.conf"
#listener 1883
#allow_anonymous true
#cd "C:\Program Files\mosquitto"
# .\mosquitto.exe -c .\mosquitto.conf -v