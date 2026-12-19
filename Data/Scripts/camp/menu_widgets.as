// Retained menu widgets shared by the camp board and Your character.
IMContainer@ root;

FontSetup NameFont(const string &in text, FontSetup base) {
    for(uint i = 0; i < text.length(); ++i) {
        if(text[i] >= 128) {
            return FontSetup("Lato-Regular", base.size, base.color, true);  // (the game fonts have no Cyrillic)
        }
    }
    return base;
}

void Panel(const vec2 &in at, const vec2 &in size, const vec4 &in color) {
    IMImage panel(white_background);
    panel.setSize(size);
    panel.setColor(color);
    panel.setClip(false);
    root.addFloatingElement(panel, "panel" + at.x + "_" + at.y, at, 0);
}

void Brush(const vec2 &in at, const vec2 &in size, float alpha) {
    IMImage brush(brushstroke_background);
    brush.setSize(size);
    brush.setAlpha(alpha);
    brush.setClip(false);
    root.addFloatingElement(brush, "brush" + at.x + "_" + at.y, at, 1);
}

IMText@ Text(const string &in text, FontSetup font, const vec2 &in at, int z = 3) {
    IMText t(text, NameFont(text, font));
    root.addFloatingElement(t, "text" + at.x + "_" + at.y + "_" + text.length(), at, z);
    return t;
}

// A button in the menus' style: the thin diamond, its label; disabled = grey, no message
void Button(const string &in label, const string &in message, const vec2 &in at, float width, bool enabled = true, bool selected = false) {
    float height = 90.0f;
    IMContainer box(width, height);
    box.setAlignment(CACenter, CACenter);
    IMImage background(button_background_diamond_thin);
    background.setSize(vec2(width, height));
    background.setClip(false);
    // (a child's layer is fixed when it is added: the box is still at 1 then, so 1 would put the
    // frame level with the panels behind it, and the unstable z sort hid some frames under them)
    box.addFloatingElement(background, "bg", vec2(0.0f), 3);
    int px = min(46, int((width - 38) / max(1, int(label.length())) * 1.42f));
    FontSetup font("edosz", max(23, px), enabled ? HexColor("#E6E6E6") : HexColor("#5A5A5A"), true);
    IMText text(label, NameFont(label, font));
    if(selected) text.setColor(HexColor("#F2C759"));
    text.setZOrdering(5);
    box.setElement(text);
    if(enabled) {
        box.sendMouseOverToChildren(true);
        text.addMouseOverBehavior(text_color_mouse_over, "");
        background.addMouseOverBehavior(IMMouseOverScale(move_time, 12.0f, inQuartTween), "");
        box.addLeftMouseClickBehavior(IMFixedMessageOnClick(message), "");
        box.addLeftMouseClickBehavior(button_press_sound, "");
        box.addMouseOverBehavior(button_hover_sound, "");
    } else {
        background.setColor(vec4(0.5f, 0.5f, 0.5f, 1.0f));
    }
    root.addFloatingElement(box, "button_" + message, at, 4);
}
