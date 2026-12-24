// Retained menu widgets shared by the camp board and Your character.
IMContainer@ root;

FontSetup NameFont(const string &in text, FontSetup base) {
    for(uint i = 0; i < text.length(); ++i) {
        if(text[i] == 0xEE) {
            i += 2;  // (a controller's button: in every font)
        } else if(text[i] >= 128) {
            return FontSetup("Lato-Regular", base.size, base.color, true);  // (the game fonts have no Cyrillic)
        }
    }
    return base;
}

// The boards in the camp fill the screen's height: smaller with the menus' size (Settings, Screen), never bigger
void BoardSpace(bool on) {
    MenuSpace(on, 1.0f);
}

void Panel(const vec2 &in at, const vec2 &in size, const vec4 &in color) {
    IMImage panel(kInkPlate);
    panel.setSize(size);
    panel.setColor(color);
    panel.setClip(false);
    root.addFloatingElement(panel, "panel" + at.x + "_" + at.y, at, 0);
}

void Brush(const vec2 &in at, const vec2 &in size, float alpha) {
    IMImage brush(kInkBrush);
    brush.setSize(size);
    brush.setColor(InkAlpha(kInkRust, alpha));
    brush.setClip(false);
    root.addFloatingElement(brush, "brush" + at.x + "_" + at.y, at, 1);
}

IMText@ Text(const string &in text, FontSetup font, const vec2 &in at, int z = 3) {
    IMText t(text, NameFont(text, font));
    root.addFloatingElement(t, "text" + at.x + "_" + at.y + "_" + text.length(), at, z);
    return t;
}

// A button in the menus' style: a plate (ink_menu.as), its label; disabled = grey, no message
void Button(const string &in label, const string &in message, const vec2 &in at, float width, bool enabled = true, bool selected = false) {
    float height = 90.0f;
    IMContainer box(width, height);
    box.setAlignment(CACenter, CACenter);
    IMImage background(kInkPlate);
    background.setColor(selected ? kInkRust : vec4(0.16f, 0.145f, 0.13f, 0.95f));
    background.setSize(vec2(width, height));
    background.setClip(false);
    // (a child's layer is fixed when it is added: the box is still at 1 then, so 1 would put the
    // frame level with the panels behind it, and the unstable z sort hid some frames under them)
    box.addFloatingElement(background, "bg", vec2(0.0f), 3);
    int px = min(46, int((width - 38) / max(1, int(label.length())) * 1.42f));
    FontSetup font("edosz", max(23, px), enabled ? kInkLine : kInkFaint, true);
    IMText text(label, NameFont(label, font));
    if(selected) text.setColor(vec4(1.0f));
    text.setZOrdering(5);
    box.setElement(text);
    if(enabled) {
        box.sendMouseOverToChildren(true);
        text.addMouseOverBehavior(text_color_mouse_over, "");
        background.addMouseOverBehavior(ink_plate_solid, "");
        box.addLeftMouseClickBehavior(IMFixedMessageOnClick(message), "");
        box.addLeftMouseClickBehavior(button_press_sound, "");
        box.addMouseOverBehavior(button_hover_sound, "");
        AddControllerItem(box, IMMessage(message));
    } else {
        background.setColor(vec4(0.1f, 0.09f, 0.08f, 0.8f));
    }
    root.addFloatingElement(box, "button_" + message, at, 4);
}
