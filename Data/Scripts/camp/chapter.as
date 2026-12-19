// Called only after the campaign has awarded progress and chosen its branch.
bool CampChapterEnd(string next_id) {
    if(!Online_LobbyIsHost() || Online_LobbyState() != "playing") return false;
    JSON next;
    if(!next.parseString(Online_LobbyCard()) || next.getRoot()["mode"].asString() != "story") return false;
    bool onward = next.getRoot()["continue"].asBool() && next_id != "";
    string json = "";
    if(next_id != "") {
        string campaign_id = GetCurrCampaignID();
        Campaign campaign = GetCampaign(campaign_id);
        ModLevel lvl = campaign.GetLevel(next_id);
        next.getRoot()["level_id"] = JSONValue(next_id);
        next.getRoot()["level"] = JSONValue("Data/Levels/" + lvl.GetPath());
        next.getRoot()["title"] = JSONValue(campaign.GetTitle() + ": " + lvl.GetTitle());
        next.getRoot()["thumb"] = JSONValue(lvl.GetThumbnail());
        json = next.writeString();
    }
    Online_LobbyRequest("chapter", json);
    if(onward) return false;
    Online_LobbyBackToCamp();
    LoadLevel(Online_LobbyCampPath());
    return true;
}
