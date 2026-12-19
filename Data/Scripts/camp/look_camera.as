// The look's preview camera, for level scripts (the dressing room, the camp's Character panel)
// The look's preview camera (the dressing room, the camp's Character panel): `dist` m from the
// character's feet toward `ahead`, `height` up, aimed to its right so it stands in the left part
// of the screen, clear of the panel on the right
void LookCamera(const vec3 &in feet, const vec3 &in ahead_in, float dist, float height, float aim_up) {
    vec3 ahead = ahead_in;
    ahead.y = 0.0f;
    ahead = length(ahead) > 0.01f ? normalize(ahead) : vec3(1.0f, 0.0f, 0.0f);
    vec3 cam = feet + ahead * dist + vec3(0.0f, height, 0.0f);
    vec3 right = normalize(cross(ahead * -1.0f, vec3(0.0f, 1.0f, 0.0f)));
    vec3 target = feet + vec3(0.0f, aim_up, 0.0f) + right * (dist * 0.42f);
    camera.SetPos(cam);
    camera.LookAt(target);
    camera.SetDistance(0.0f);
    camera.SetFOV(52.0f);
    UpdateListener(cam, vec3(0.0f), camera.GetFacing(), camera.GetUpVector());
}
