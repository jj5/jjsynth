# jjsynth

A USB midi synth.

## udev rules for libvirt USB integration

In the following replace 'myvm' with the name of the VM.

### udev rule for jj5 jjsynth

When the board appears on the host, a udev rule tells libvirt to attach it to the VM. This works without the viewer window open, doesn't use SPICE redirection channels, and reattaches the board every time it resets or is reflashed.

1. Find the VM's name (I'll call it myvm below; use yours):

virsh -c qemu:///system list --all

2. Create /etc/libvirt/jjsynth-usb.xml:

```xml
<hostdev mode='subsystem' type='usb' managed='yes'>
  <source>
    <vendor id='0x1209'/>
    <product id='0x0001'/>
  </source>
</hostdev>
```

3. Create /etc/udev/rules.d/90-jjsynth-vm.rules (keep each rule on one line):

```udev
ACTION=="add", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="1209", ATTR{idProduct}=="0001", RUN+="/usr/bin/virsh -c qemu:///system attach-device myvm /etc/libvirt/jjsynth-usb.xml --live"
ACTION=="remove", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ENV{PRODUCT}=="1209/1/*", RUN+="/usr/bin/virsh -c qemu:///system detach-device myvm /etc/libvirt/jjsynth-usb.xml --live"
```

The remove rule tidies up when the board disconnects. If libvirt has already removed the device by itself, the command just fails, which does no harm.

4. Reload the rules, then unplug the board and plug it back in:

sudo udevadm control --reload

For the ST-Link, copy both files with vendor 0483 and product 3752. In the remove rule, use ENV{PRODUCT}=="483/3752/*": this field drops leading zeros. You'd also need to untick the ST-Link in the SPICE viewer so it isn't held by both.

### udev rule for STLink debugger

For the ST-Link you need two more files on the host, in the same pattern as the board's: one that tells libvirt which device to attach, and one udev rule file. Replace myvm with your VM's name.

1. /etc/libvirt/stlink-usb.xml

```xml
<hostdev mode='subsystem' type='usb' managed='yes'>
  <source>
    <vendor id='0x0483'/>
    <product id='0x3752'/>
  </source>
</hostdev>
```

2. /etc/udev/rules.d/90-stlink-vm.rules (keep each rule on one line)

```udev
ACTION=="add", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="0483", ATTR{idProduct}=="3752", RUN+="/usr/bin/virsh -c qemu:///system attach-device myvm /etc/libvirt/stlink-usb.xml --live"
ACTION=="remove", SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ENV{PRODUCT}=="483/3752/*", RUN+="/usr/bin/virsh -c qemu:///system detach-device myvm /etc/libvirt/stlink-usb.xml --live"
```

In the remove rule, the vendor is written 483, not 0483, because udev's PRODUCT field drops leading zeros.

3. Activate it:

In the SPICE viewer, untick the ST-Link under File → USB device selection, so SPICE and libvirt don't both try to claim it.

Run sudo udevadm control --reload.

Unplug the ST-Link and plug it back in.
Inside the VM, lsusb should then show 0483:3752 STMicroelectronics ST-LINK/V2.1. Let me know when the ST-Link and the board both show up, and I'll check amidi -l for jjsynth and send it some test notes.

