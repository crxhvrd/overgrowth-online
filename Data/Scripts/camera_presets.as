//-----------------------------------------------------------------------------
//           Name: camera_presets.as
//    Description: The follow camera's presets, for Settings > Camera (settings.as)
//                 and for the key that steps through them in the game
//                 (gameplay/finisher.as). A preset is a set of ocam_* config keys.
//                 Sliders moved by hand are nobody's preset: they are kept as
//                 "Mine" before anything replaces them, and are one of the views.
//-----------------------------------------------------------------------------

const array<string> kCameraPresets = {"Classic", "Close", "Action", "Cinematic", "Tactical"};
const array<string> kCameraPresetValues = {"",
    "ocam_distance=1.5,ocam_height=0.05,ocam_shoulder=0.35,chase_camera_fov=80",
    "ocam_distance=2.4,ocam_speed_pull=0.6,ocam_fight_pull=0.6,ocam_speed_fov=10,chase_camera_fov=95",
    "ocam_distance=3.2,ocam_height=0.15,ocam_shoulder=0.3,ocam_rot_smooth=0.85,ocam_follow_smooth=0.9,ocam_swing=0.5,ocam_shake=0.5,chase_camera_fov=70",
    "ocam_distance=4.5,ocam_height=0.8,ocam_fight_pull=0.8,ocam_lock=0.4,chase_camera_fov=90"};
// What a preset sets back first: the view and the feel
const string kCameraClassic = "ocam_distance=2,ocam_height=0,ocam_shoulder=0,chase_camera_fov=90,ocam_aim_dist=0.25,ocam_speed_pull=0," +
    "ocam_fight_pull=0,ocam_speed_fov=0,ocam_rot_smooth=0.5,ocam_follow_smooth=0.8,ocam_zoom_smooth=0.95,ocam_shake=1,ocam_lock=0,ocam_swing=0,ocam_radius=0.15";
const string kCameraMine = "Mine";
const string kCameraFirstPerson = "First person";

void SetKeys(const string &in values) {
    array<string>@ pairs = values.split(",");
    for(uint i = 0; i < pairs.length(); ++i) {
        array<string>@ pair = pairs[i].split("=");
        if(pair.length() == 2) SetConfigValueFloat(pair[0], atof(pair[1]));
    }
}

string CameraMineSaved() {
    return ConfigHasKey("ocam_mine") ? GetConfigValueString("ocam_mine") : "";
}

// The keys as they are now
string CameraValues() {
    array<string>@ pairs = kCameraClassic.split(",");
    string all;
    for(uint i = 0; i < pairs.length(); ++i) {
        array<string>@ pair = pairs[i].split("=");
        all += (i == 0 ? "" : ",") + pair[0] + "=" + (ConfigHasKey(pair[0]) ? GetConfigValueFloat(pair[0]) : atof(pair[1]));
    }
    return all;
}

// The preset they are, "Mine" if none
string CameraNow() {
    array<string>@ now = CameraValues().split(",");
    for(uint p = 0; p < kCameraPresets.length(); ++p) {
        array<string>@ base = kCameraClassic.split(",");
        array<string>@ own = kCameraPresetValues[p].split(",");
        bool same = true;
        for(uint i = 0; i < base.length() && same; ++i) {
            array<string>@ want = base[i].split("=");
            for(uint j = 0; j < own.length(); ++j) {
                array<string>@ over = own[j].split("=");
                if(over.length() == 2 && over[0] == want[0]) want[1] = over[1];
            }
            same = abs(atof(now[i].split("=")[1]) - atof(want[1])) < 0.002f;
        }
        if(same) return kCameraPresets[p];
    }
    return kCameraMine;
}

void UseCamera(const string &in name) {
    if(CameraNow() == kCameraMine) SetConfigValueString("ocam_mine", CameraValues());  // (before it goes)
    int preset = kCameraPresets.find(name);
    if(preset >= 0) {
        SetKeys(kCameraClassic);
        SetKeys(kCameraPresetValues[preset]);
    } else if(name == kCameraMine && CameraMineSaved() != "") {
        SetKeys(CameraMineSaved());
    }
}

array<string> CameraNames() {
    array<string> names = kCameraPresets;
    if(CameraMineSaved() != "" || CameraNow() == kCameraMine) names.insertLast(kCameraMine);
    return names;
}

// The next view after this one, first person after the last; its name
string NextCamera() {
    array<string> names = CameraNames();
    string next;
    if(ConfigHasKey("ocam_fp") && GetConfigValueBool("ocam_fp")) {
        SetConfigValueBool("ocam_fp", false);
        next = names[0];
    } else {
        int at = names.find(CameraNow());
        if(at == int(names.length()) - 1) {
            SetConfigValueBool("ocam_fp", true);
            return kCameraFirstPerson;
        }
        next = names[at + 1];
    }
    UseCamera(next);
    return next;
}
