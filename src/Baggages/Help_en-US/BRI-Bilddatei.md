### Image File

Image files in PNG format must first be transferred to the device.
The easiest way to do this is via the USB image upload.

- Connect the device to the USB port of the computer
- Double-click the PROG button
- -> A drive should now become visible and the PROG LED should light up
- Copy the image files to the "Inbox" directory
- Eject the drive
- -> The PROG LED starts to flicker as a signal that the files are being transferred

If a terminal is connected to the device, the command "fs" can be used to check the contents of the file system.
Note: Loading the image file ignores upper/lower case.

Alternative upload via VS Code:
- Check out the project https://github.com/RealOpenBUS/OAM-TouchRound.git
- Open the folder in Visual Studio Code with the "PlatformIO" extension installed
- Select the configuration "env:release_RP2350" in the footer.
- Copy the desired files to the "data" folder.
- Select the PlatformIO plugin on the left side
- Upload files via "Upload File System"

A very good selection of monochrome images that can be used for status tinting is the Material Design Icons
https://pictogrammers.com/library/mdi/.
When exporting, use Advanced Export and the number of pixels specified in ETS for the image file.
