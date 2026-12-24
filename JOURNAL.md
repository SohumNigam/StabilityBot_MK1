---
title: "StabilityBot MK1"
author: "sohum"
description: "Self-balancing inverted pendulum robot on ESP32-S3, working toward full 4-state LQR control with a custom PCB"
created_at: "2026-06-10"
---

# Before logging began: Initial concept and first assembly

Built the initial concept with basic IMU-to-motor response firmware
(no PID, no testing chassis yet). Hit the first major bug: the ESP32
boot-looped due to noise on boot GPIO pin 14 — solved by migrating
motor control to pin 25. Iterated quickly on a testing chassis design
in Onshape, then completed the first full assembly of the robot.

![logic diagram](Assets/image.png)

**Total time spent: 8 hours**

# June 10: First balancing test, MPU6050 signal dropouts

Goal: gather initial test results before upgrading to more reliable hardware.

Ran the first balancing test and tried to tune PID. The MPU6050
sensor signal repeatedly cut out, causing laggy, intermittent motor
response. Impossible to tune or balance as a result.

![signal dropout](Assets/image-1.png)

Suspected cause: the current breadboard prototype and jumper wire
connections are introducing mechanical and electrical noise, causing
signal drops.

Next step: design and order a BMI320 breakout board and solder
connections to the ESP32 to eliminate testing noise.

**Total time spent: 2 hours**

# June 14: Noise mitigation on the current setup

Goal: investigate what can be done to minimize noise with the
current setup, with intent to carry the findings into the future
design even after the hardware changes.

- Twisted signal wires with GND to reduce noise
- Tuned the complementary filter to smooth the angle estimate

Both changes lowered high-frequency noise and smoothed robot motion.
Signal dropouts still persist, further supporting the need for a
custom PCB.

before:
![noisy imu](Assets/image-2.png)

after:
![smooth imu](Assets/image-3.png)


**Total time spent: 1 hour**

# June 20: Chasing a software cause for signal dropout

Goal: investigate potential software causes for signal dropout.
![signal dropout](Assets/image-1.png)

- Disabled the motors
- Printed IMU readings to the serial console for debugging
- Discovered occasional watchdog timer triggers
- Added a delay to the control loop

The added delay *significantly* reduced signal dropouts during
balancing, making tuning noticeably easier. Dropouts still occur
sparsely but are much more under control now, allowing balancing
attempts to come much closer to succeeding.

**Total time spent: 2 hours**

# July 19: Custom BMI320 driver and board complete, PCB subsystems in design

![alt text](Assets/image-4.png)

![alt text](Assets/image-5.png)

BMI320 board debugging is complete and fully functioning. Root cause
was a disconnected VDDIO pin, which prevented the chip from powering
up properly. BMI320 driver firmware is nearing completion and cleanup.

PCB subsystem test boards are now in design (MCU, motor driver,
encoders). Encoders will be used to implement full 4-state LQR control.


Next: reach a fully functioning, fully integrated PCB and begin LQR
implementation.

LQR is short for Linear Quadratic Regulator and is the industry standard for optimal control in state space systems.

Credit to this paper from MIT that helped me learn it:
https://underactuated.mit.edu/lqr.html

**Total time spent: 4 hours**

# Aug 13: PCB subsystems combined into one schematic, Final PCB in design

Combined PCB subsystems into one schematic. Had to resolve a few pin conflicts

BMI320 IMU

![alt text](Assets/image-0.png)

Motor driver
![alt text](Assets/image-6.png)


Will move on to finalizing and reviweing connections. The start routing the final PCB.
Next steps will be to also finalize magnetic rotary encoder PCB and implement a cad mounting solution. To actually enable Full 4 state LQR control. I have high hpes for the stability of the final robot. Should be significantly more effective than PID.

**Total time spent: 1 hours**


# Aug 16: Putting together a tentative BOM, finalizing schematic, and going down the LQR rabbit hole

While the project is still in progress and not all parts are finalized, I still chose to put together a rough BOM to start to have an idea of what is pending and what can move forward.

![alt text](Assets/image-9.png)


Was a pain but I found the exact model of the esp32 board I used without even having it on me (Im on vacation) for the PCB. Also has been added to BOM

![alt text](Assets/image-10.png)

With this newfound knowledge, I started finalising the Schematic now that parts are confirmed (just not passive components yet). Super messy rign now will make sure to do LOTS of double checking because I rlly want this to work first try or I might not finish the project in time.

Finalized the schematic!

![alt text](Assets/image-11.png)

Still needs to be revieved and double checked but should be moving on the layout in a day or 2.

Also finished encoder PCB design.

![alt text](Assets/image-12.png)
![alt text](Assets/image-13.png)


Started working on LQR formulas derivation and simulation. Lots of juicy high level math.

The first thing I did was put together what essentially is a simplified writeup covering how LQR will be implmented specifically in my project. There is a lot I don't yet know so expect updates as I learn more about LQR.

To see my writeup about the math behind LQR, go to docs/LQR.md


**Total time spent: 5 hours**

# Aug 17: PCB layout and Started V2 CAD Model

Heres the Layout for the final PCB. Have not reviewed or added silkscreen touchups yet.

![alt text](Assets/image-14.png)

Also started designing a sleeker cad model designed to hold the PCB, motors, and battery.
I had to do this without having any of the parts on hand so I also had to spend some time looking online for part dimensions. 

![alt text](Assets/image-15.png)

Im trying to design the PCB and CAD in paralel to make sure the overall robot is as well put together as possible.


**Total time spent: 2 hours**


# Aug 18: Finalized the PCB!

After triple checking the schematic I polished and cleaned up the PCB layout and it is now ready to order.

I think it looks great!

![alt text](Assets/image-17.png)

Im planning to order it in black to lean into the liquorice theme. Maybe I'll print it with red accents as well I feel like that could look really cool.

I also spent some time working on my readme and BOM to make sure it meets the review requirments.

The BOM only is missing passive components now which will be added soon as I already have them added to my LCSC cart.

Next I need to review the encoder PCB and finally order everything.

**Total time spent: 1 hours**

# Aug 22: Ordered PCBs and almost finished BOM

I ordered both the main PCB board and encoder PCB in black and red respectivley to lean into the Liquorice theme. Honestly I dont think it will look that good but we will have to see.

![alt text](Assets/image-18.png)

**Total time spent: 1 hours**


# Sep 3: Tragic PCB design fail

I got my hands on both PCBs but there appears to be a problem with the main board.

![alt text](Assets/image-22.png)

The devboard doesnt fit in its spot
I found out that if i put in the female headers at an angle i can barley fit the board in so thats a super temporary fix that allows me to start testing it.

Side note: I think the black color looks relly sleek and it'll go quite well with the black body.

Im just waiting on the componenets to arrive now and i will begin the first final assembly.

I also worked on the BMI320 driver firmware and ran into a very weired issue with the accel and gyro fusion portion.

There was a significant delay of a few seconds when i tilted the sensor before its actual angle output even updates. I suspect this error to be unrelated to my driver because its the same maths that i used for my MPU6050 driver and it works perfectly. Still not fully ruling out a firmware bug though.

I also continued the design of the CAD chassis. It looks basically the same i just added space for the encoder PCBs and main Board.


**Total time spent: 2 hours**


# Sep 13: Debugging the PCB

The assembled PCB does not work as expected. When reading BMI320 (IMU) outputs, it returns all default values meaning either the design of the PCB caused the chip to fry/not be connected correctly, or i did a bad job soldering and also fried the chip. I will try swapping out the chip and being more careful.

Note: firmware issues are ruled out because the sensor worked just fine on my breakout board which was tested using the same driver and also a very similar schematic.

Resoldered the chip and saw no difference so no idea what the issue is

![alt text](Assets/PXL_20261213_233417642~2.jpg)

**Total time spent: 2 hours**

# Sep 21: Debugging the PCB & CAD updates


Tested out the motor driver today and it works perfectly on the first try which is great to see.

I have no idea what I did, but the BMI320 is now working flawlessly for absolutley no reason. Honestly worried it will just randomly break again tomorrow.

Considering that it just started working overnight tells me that it was definetly a soldering issue and some environmental change in temperature or humidity fixed it.

Now I Just need to test the encoders and write a driver for them

But I will also first start to work towards 2 state LQR control based on the IMU readings (No encoders yet even though I have them on hand). I haven't ordered the diametric magnets yet.

![alt text](Assets/image-23.png)


**Total time spent: 1 hours**

# Sep 22: Debugging the PCB & CAD updates

Worked on getting the BMI320 driver integrated into the current firmware now that everything it working. I also found a good diametric magnet listing that is affordable and ordered them from digikey.

![alt text](Assets/image-24.png)


**Total time spent: 1 hours**

# Oct 2: PCB fully working, CAD finished, 2-state LQR planning

The PCB is now fully functional: BMI320, motor driver, and the rest all work on the final board. The CAD chassis is also done. I put the old PID firmware on the new design, but it doesn't balance and is hard to tune, which confirms my decision not to spend time on PID. The encoder PCBs are assembled, but I haven't written their driver yet. I spent the session learning the physics behind LQR so the first 2-state controller actually makes logical sense

![alt text](Assets/PXL_20261214_133427501.jpg)

**Total time spent: 0.5 hours**


# Oct 3: LQR firmware and telemetry update

I wrote the new 2-state LQR firmware and updated the telemetry (`telemetry.c/.h` and the HTML dashboard) to match. I removed the PID items and kept every other display. I considered adding Q/R matrix tuning to the dashboard, but decided against it for now. K1 and K2 are compile-time constants, and the dashboard shows the control terms, the gains, and the target angle. The entire dashboard is mde with AI which I think is ethical because its purley for debugging and doesnt serve a significant technical or functional purpouse.


![alt text](Assets/image-25.png)


**Total time spent: 1 hours**


# Oct 9: First 2-state LQR run on the robot

The 2-state LQR is running on hardware. The dashboard shows control output pinned at ±100% with jitter around the target, and the robot can't recover from errors beyond about 15°. Not sure why but even after lots of tuning im having problems and it struggles to balance for even a second.

![alt text](Assets/PXL_20261005_010300500.jpg)

**Total time spent: 1 hours**


# Oct 10: LQR Gain tuning 

With K_PWM = 0.13, the robot oscillates close to the target for about 1 s, then falls on larger errors. At K_PWM = 0.2 it oscillated harshly. The usable gain range looks narrow. It seems that the motors saturate very early. This makes me want to belive that the motors may not be powerful enough but I will continue to look for other causes.

![alt text](Assets/image-26.png)

**Total time spent: 0.5 hours**


# Oct 17: Found the cause of poor balancing

Turns out there was a mistake in the firmware I wrote that uses the wrong axis of the gyro to calculate derivitave gains wheich means that there was basically 0 correction for angular acelleration. Switching it to the correct axis quickly showed to be one one of the key causes of poor balancing.

Basicaly my code was using

```cpp
float err_dot = dev.gyro_x;
```

instead of gyro_y.

I also hot glued the battery lower on the chassis to help with the issue of the motors saturated early because a lower COM means they have to do less work but react faster. To allow for this I also doubles the control loop rate to now run at 200hz.

![alt text](Assets/PXL_20261101_204808069.jpg)

I am still seing some problems in the form of what seems to be stady state error which I'm hoping the additon of wheel encoders and 4-state LQR will fix.


**Total time spent: 0.5 hours**


# Oct 22: Encoder driver creation and initial testing

The diametrically magnetized magnets arrived, so the encoders are ready to test. I used AI to put together a minimal driver and then used the framework to tailor it the needs of my project. The magnets are glued to the axle of the motor casings and the AS5600 board sits on the chassis with hot glue about 3mm away. Readings from the sensor show that accurrasy and noise suppression would be improved if I move the magnet and chip closer together. This will be done in the next version of the CAD. Additionally, the main PCB doesnt have connection points for AS5600 power and GND (I'm honestly not sure how I forgot to add that) so I had to solder them directly to the ESP32. Next version will defenetly include those connections because the wiring is starting to feel a little excessive.

![alt text](Assets/PXL_20261128_172531230.jpg)

**Total time spent: 2 hours**

# Nov 06: Encoder implementation and calculator updates + Whats next for this project


![alt text](Assets/PXL_20261214_134848872.jpg)

I got the encoders working by just soldering them on to the the  power points of the main PCB and updated the main.c firmware to handle init and rotation tracking using the driver I made.


I adjusted the LQR calculator python script to incorporate 4 state control and calculate the new K3 and K4 gains.

```python
Q = np.diag([1/np.deg2rad(1.8)**2, 1/0.6**2, 1/X_TOL**2, 1/V_TOL**2])
R = np.array([[1/U_MAX**2]])

P = solve_continuous_are(A, B, Q, R)
K = np.linalg.solve(R, B.T @ P)
```

Now returns 4 gains.

I'm still in the process of tuning these values but it seems that these encoders will be able to kill a lot of the steady state error I was seeing before. 

Once I can get this somewhat working, I will probably either call the project finished or start working on a cleaned up verion with the following chages to polish the project further:


Turns out i was right to initially think that a higher center of mass was batter for balancing. However, moving the batttery lower did seem to help so i will look into it.
Whats next
- Move the battery to optimize COM and MOI.
- Move magnets and encoder closer to gether in the CAD design to reduce encoder noise
- Test and tune LQR further with these changes


Just for polish (low priority)
- Include wiring channels in the cad design to stop the robot from looking like a beehive
- Update PCB to include all conncetion points (because I forgot encoder power) in places that make sense relative the the CAD 


**Total time spent: 1 hours**




# Dec 14: IT WORKED

I hot glued the battery as high as i could on the chassis to raise the cnetr of mass and the took some time to start tunung the LQR gains.

I noticed that the robot seemed to balance well close to target but whe it drifted off the error just compounded and is couldn' recover.

I tried to fix this by raising the K3 (positonal error) gain, but the issue got worse.

This was a tell tale symptom that the encoders were actually doing the opposite of what they were supposed to so i swapped their control signes and it started balancing.

The robot can now balance easily for 30+ seconds, albeit it oscilates slowly around the target meaning i likley need to raise K4(positional acelleration).

![alt text](Assets/StabilityBot_LQR_Demo.mp4)

