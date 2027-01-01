https://www.aliexpress.com/item/1005006353228764.html

Keypad buttons (except tap tempo) and the small-2/big knob clicks use a
30 ms per-button press lockout: the first press acts immediately, and another
press of that same button within 30 ms is ignored. Encoder rotation and tap
tempo are not filtered. Releases are still handled normally.

Small knob 1:
	click = OnExtrasPress top=0xc0000, code=0xe2
	anticlockwise = OnExtrasPress top=0xc0000, code=0xea
	clockwise = OnExtrasPress top=0xc0000, code=0xe9

Small knob 2:
	click = OnPress key=0035
	anticlockwise = OnPress key=0034
	clockwise = OnPress key=0036

Big knob:
	click = OnPress key=0038
	anticlockwise = OnPress key=0037
	clockwise = OnPress key=0039


key top left = OnPress key=0004
key bottom right = key=000f


