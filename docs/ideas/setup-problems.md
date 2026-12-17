I'm running into a bit of a problem with the current firmware/platform setup. We have the CP/M machine and the Z80 firmware and both run reasonably well. They are effectively using the same core hardware in both cases to emulate a virtual version of two different machines. We're planning to add a third variant here in the near future.

What I want, is a set of systems that effectively have the same "framing" around them. This means, that the look and feel of Setup across the two systems should be as close to each other as possible. It should follow something akin to the way a PC bios functions. I've mentioned classic AMI bios  in the past with the Tab and Pane styel layout, Phoenix Bios does something very similar. Unfortunatley, what we currently have is a set of similarly behaved fields in a mish-mash of differing UI strutures and behaviors.

To fix this, We'll need a structural break down of both bios interfaces that lists what fields exist on each "page" of the bios, what hardware backs them, and the save/load behavior. Once we have that break down. I'd like to identify the common elements, and break things down so we have an appropriate set of configuration pages/widgets for each piece of hardware on the host system. It should still be possible for the different firmwares to create their own widgets, but the default for anything that supports shared hardware on a "board" should be a widget that is in the platform rather than on the host firmware. A particular board firmware may disable (i.e. not include) one of these widgets but it should not create it's own. 

Structurally, something like the AMI/Phoenix bios style ui (i.e. the Tab/Pane layout with common navigation) should be used for the top level framing. This should be the same on *all* firmwares using the core platform.

Let's create a plan based on this, we can then implement it in the keyboard test app as a starting point before refactoring the trs-80 and cp/m machine/terminal firmwares.

