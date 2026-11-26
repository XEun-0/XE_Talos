<!-- 
------------------------------------------------------
XEun-0 2026 https://github.com/XEun-0/XE_Talos 
------------------------------------------------------
-->
This is the Talos Vertical Payload and Carriage Software

To build the tester2 platform

platformio run -e tester2 -t upload -t monitor

To build the regular platform

# Upload and monitor with default env (esp32dev)
platformio run -e test_enable -t upload -t monitor