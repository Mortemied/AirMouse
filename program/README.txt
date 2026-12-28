AIRMOUSE 17

Your hand in front of a camera moves the cursor, clicks, drags and scrolls. If you like, your gaze can make the cursor jump to where you're looking.
You need Windows 10 or 11 and any camera. The internet is needed only for updates.

GETTING STARTED
If you downloaded the archive from GitHub, extract all of it first (right-click, "Extract All"), then open the "program" folder. The app can't run from inside the archive.
Double-click AirMouse.exe. Keep the files next to it: the app won't open without them.
The app isn't signed, so Windows may show a blue "Windows protected your PC" window. Click "More info", then "Run anyway".
No such button? Then Smart App Control is on in Windows 11. It blocks unsigned apps, so AirMouse can't run with it.
Choose a mode, a camera and where it is, then calibrate your hand. This takes about two minutes.
Gaze has two calibrations: Precise, about 5 minutes with breaks, and Quick, under two minutes. First, secure the camera or phone so it can't slip.
You can choose English or Russian on the first screen and in Settings.

IF YOU USED AN EARLIER VERSION
Gaze is more accurate now because AirMouse looks at the eyes themselves, not just at points around them. After version 16 or earlier, you need to recalibrate gaze once.
Not now? Choose "Keep the old one for now". Your other settings stay as they were.

THE APP WINDOW
Home          camera, control mode, the "Turn on control" button and three mouse buttons that light up yellow when pressed
Camera        which camera to use, where it is and how well it sees your hand
Gestures      all the gestures. Select one and the drawn hand shows you how to do it
Gaze          where you're looking, accuracy check and gaze settings
Calibration   step-by-step calibration for hand and gaze
Settings      speed, shortcuts, language, overlay, updates

SHORTCUTS
F8   turn hand on or off
F7   switch between "Hand only" and "Hand and gaze"
F9   log a mistake
You can choose other keys in Settings.

GESTURES
Move            raise your hand, open your palm to the camera and move
Left click      tap your thumb and index finger together. Twice in a row: double-click
Right click     tap your thumb and middle finger together. Keep your index finger out of the way
Drag            hold your thumb and index finger together and move. Thumb and middle finger hold the right button the same way
Both buttons    hold one button and touch your thumb with the other finger too
Wheel           raise your index and middle fingers and bend the others
                Lower them right away: wheel click
                Move up or down: scroll. The farther you move, the faster it goes. Open your palm to stop
                Keep still for 1.2 seconds: the wheel is held until you lower your fingers. You can change the time in Settings
Pause           make a fist: the cursor freezes. Move your hand, open it, and the cursor continues from the same spot
If your hand is lowered or turned away, it won't start a new click. If you turn your hand away while dragging and then open your fingers, it takes 3 to 4 seconds to release.
Your regular mouse always works. Move it, and the hand gives way at once and releases any button.
AirMouse follows the first hand you raise. To switch hands, take both out of view and raise the one you want.
To practice, open Gestures and click "Test gestures".

HAND CALIBRATION
AirMouse beeps when it's time to make each gesture, and asks for each one several times. New in this version: 4 left and 4 right clicks with your palm turned sideways, because hands often turn while you work.
It then picks the settings that suit your hand and shows how often each gesture was recognized. "Undo changes" brings the old settings back.

GAZE
Look at a spot, move your hand toward it, and the cursor is already close. Your hand does the rest. Looking alone never moves the cursor.
There's another way on the Gaze page: the cursor jumps when you raise only your index finger.
Gaze never clicks or scrolls. It does block clicks while you look away from the screen, but you can turn that off.
Gaze is rough, accurate to within several centimeters. It works on the main screen.
Each time you start the app, gaze asks for a quick check: fifteen dots, about 30 seconds. You change how you sit twice along the way, so gaze holds up better when you move.
AirMouse gradually adjusts gaze as you click. If you change position and gaze starts to miss, click with your hand two or three times while looking at what you click, or choose "Adjust".
If the camera gets moved, put it back or adjust gaze, which takes 30 seconds. Your hand works as usual in the meantime.
If your camera follows your face (Center Stage, auto framing in Camo), turn that off: it throws gaze off.

GAZE CALIBRATION
Only a dot stays on the screen. Look at its center until the ring closes. You don't have to freeze. Press Space to end a break early, or Esc to stop.
Sit the way you usually work. AirMouse will then ask you to change position and move your head.
At the end you see where on the screen gaze is accurate and where it isn't. "Add more dots" takes a few more dots in the weak areas.

UPDATES
Open Settings and click "Check for updates". If there's a new version, AirMouse offers to download it, checks the files and opens it for you.
The new version goes into a new folder next to the old one. Your calibrations are copied over and the old folder stays. Your old shortcut opens the new version too.
Changed your mind? Click "Go back to previous version".
AirMouse goes online only when you use this button, and only to GitHub: github.com/Mortemied/AirMouse

WHAT IS STORED ON YOUR COMPUTER
AirMouse doesn't save videos or photos and doesn't send anything anywhere. The Google MediaPipe recognition library can send usage statistics to Google, so AirMouse blocks its internet access.
Gaze calibration stores small images of your eyes as numbers, points on your face and where you were asked to look. Hand calibration stores hand points. There is also a gaze log: when gaze moved the cursor or blocked a click, and where you clicked.
All of this is kept in the "dannye" folder next to the app and in %LOCALAPPDATA%\Ruka. The Ruka folder also has your settings and the app log, airmouse.txt, which helps if something breaks.
If you give the app to someone else, leave out the "dannye" and "oshibki" folders.
To remove everything, close AirMouse, then delete every AirMouse folder, old and new (each update adds one), and %LOCALAPPDATA%\Ruka.

IF THE HAND GETS IT WRONG
If it clicks by itself or drops what you were dragging, press F9 right away. Hand points from the last 15 seconds are saved to the "oshibki" folder, plus gaze numbers if gaze is on. No video is saved. Results of "Try the gestures" and the camera name are saved there too.

THE OVERLAY
The frame is what the camera sees, and the white dot is your palm.
White ring       your hand is visible but not in control: open your palm to the camera
Yellow dot       a button is pressed. The text below the frame says which one
Gray dot         your hand was lost here, so bring it back
Red edge         your hand is about to leave the frame on this side
Two bars         fist, paused
Clicks go through the overlay. You can change its corner and size, or hide it, in Settings.

USING A PHONE OVER USB WITHOUT CAMO
You need Android 12 or later. If there is no adb.exe in the "adb" folder next to the app, download "Platform-Tools for Windows" once from developer.android.com/tools/releases/platform-tools
and copy three files from the archive to the "adb" folder: adb.exe, AdbWinApi.dll and AdbWinUsbApi.dll. Updates carry them over for you.
In the camera list, choose "Android phone (USB)" and agree.
Nothing is installed on the phone: AirMouse copies one temporary scrcpy file and deletes it afterward.
You need to turn on USB debugging:
  In the phone's Settings, open "About phone" and tap "Build number" seven times. On Xiaomi and Redmi, tap "OS version" or "MIUI version" instead.
  Find "Developer options" in Settings and turn on "USB debugging".
  Plug in the cable and tap "Allow" when the phone asks.
USB debugging gives the computer a lot of control over the phone, so allow it only on your own computer. Turn it off when you no longer need it.
Camo, DroidCam, Iriun and regular cameras work too.

TROUBLESHOOTING
The camera doesn't work: close apps that may be using it, such as Zoom, Discord, Teams or OBS.
The hand doesn't work in Task Manager and other administrator windows: turn on "Work in administrator windows" in Settings. Windows will ask for permission every time the app starts.
There are two AirMouse entries in Task Manager: that's normal. Close the app window and both will close.
