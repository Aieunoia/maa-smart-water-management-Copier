# maa-smart-water-management-Copier
Smart IoT system for water management, leak detection and intelligent irrigation.
# Ma'a — Smart Water Management System

## 1. Project Overview

**Ma'a** is an intelligent IoT-based water management system designed to reduce water waste through real-time monitoring, data analysis and automated control.

The project focuses on two main applications:
- **Intelligent Leak Detection:** Detecting abnormal water consumption patterns and identifying potential leaks.
- **Intelligent Irrigation:** Optimizing irrigation based on soil moisture measurements and weather forecasts.

## 2. Project Objectives

- Reduce unnecessary water consumption.
- Detect potential water leaks.
- Optimize irrigation according to actual soil conditions.
- Use weather forecasts to avoid unnecessary irrigation.
- Automate water management using IoT technologies.
- Monitor and visualize water consumption data.

## 3. System Architecture

The system follows an IoT architecture:

1. **Sensing Layer:** ESP32 and sensors collect environmental and water consumption data.
2. **Communication Layer:** MQTT and HiveMQ transmit data between devices and the platform.
3. **Processing Layer:** Node-RED processes measurements and applies decision-making rules.
4. **Application Layer:** InfluxDB stores data, Grafana displays dashboards, and Telegram sends notifications.

## 4. Technologies Used

| Technology | Purpose |
|---|---|
| ESP32 | Microcontroller |
| Wokwi | IoT simulation |
| MQTT | Communication protocol |
| HiveMQ | MQTT broker |
| Node-RED | Data processing and automation |
| InfluxDB | Time-series database |
| Grafana | Data visualization |
| Telegram | Notifications |
| Open-Meteo API | Weather forecasts |

## 5. Project Structure

- `irrigation/` — Intelligent irrigation module.
- `leak-detection/` — Water leak detection module.
- `infrastructure/` — MQTT, Node-RED and database configuration.
- `dashboard/` — Monitoring interface.
- `documentation/` — Technical documentation and reports.

## 6. Team

This project is developed by a team of three members.

Each member contributes to the development and integration of the system.

## 7. Project Status

Currently under development.
