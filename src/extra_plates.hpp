// The plates of the game that no shop sells: police, military, dealers' signs and so on.
// Cars in traffic wear them, and they are put on the car as the part they are.
//
// Every plate of the game is there in two sizes, one for cars and one for motorcycles. A
// car with the small one has a tiny plate (tests 2 to 7 did that), so the size matters.
// Which numbers are plates, and which two belong together: Vice City Studio
// (github.com/DVS-code/Vice-City-Studio). None of its code or files is included. The names
// here are DMVI's own, after what the plate says. Each number is still asked for its slot
// in the game before it is offered.
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace extra_plates {

struct Plate {
    uint32_t car, bike;
    const char *group, *name;
    // A dealer's sign: the game writes no text on it.
    bool blank() const { return std::string_view(group) == "DEALER"; }
};
inline constexpr Plate kAll[] = {
    {0xF39396B1, 0x58A8D6C3, "TRAFFIC", "Leonida Citrus Fields"},
    {0x68D909E2, 0x73F8482B, "TRAFFIC", "Leonida Red"},
    {0xCBAAD35B, 0xA12D7D79, "TRAFFIC", "Leonida Crimson"},
    {0xFB4FAD78, 0x89205935, "TRAFFIC", "United States Yellow"},
    {0x53053264, 0x17889928, "TRAFFIC", "Plain White"},
    {0xC50BCB75, 0x3A2DDA3F, "TRAFFIC", "City Skyline"},
    {0xF37E8423, 0x97A0FFA7, "TRAFFIC", "Desert"},
    {0x1116D187, 0x75921307, "TRAFFIC", "Desert Sunset"},
    {0x8B99F1D5, 0x44553FCB, "OFFICIAL", "For Official Use Only"},
    {0x56DFECD0, 0xF4EFA881, "OFFICIAL", "City"},
    {0x9E57E129, 0x3D97686B, "OFFICIAL", "County"},
    {0xE2B5D2CF, 0xDFBE005E, "OFFICIAL", "State"},
    {0x6DD5E616, 0x9BC5F51F, "OFFICIAL", "State Trooper"},
    {0xD061F37A, 0xFF25AE9F, "SERVICE", "Female Veteran"},
    {0xF674E42A, 0x75ADC136, "SERVICE", "Mile Zero Air Station"},
    {0x97CCAE48, 0x6337906C, "SERVICE", "Support Our Troops"},
    {0x6BEFB370, 0x250BDCB4, "SERVICE", "Veteran"},
    {0x8944721A, 0x0E47818E, "SERVICE", "Support Firefighters"},
    {0x15D5F90A, 0x6CBB5ABE, "SERVICE", "Our City's Heroes"},
    {0x42F9E990, 0x6EFAE2E4, "SERVICE", "U.S. Marine Corps"},
    {0xFF264962, 0x2EB755E7, "SERVICE", "U.S. Army"},
    {0xD2494CBE, 0xC5375714, "SERVICE", "U.S. Navy"},
    {0xD87FA63A, 0x09B4D3EF, "SERVICE", "U.S. Air Force"},
    {0xECB835C2, 0x80830E8B, "SERVICE", "U.S. Space Corps"},
    {0x527D8C70, 0x7C9C7377, "SERVICE", "U.S. Army Marauders"},
    {0x77E265DF, 0x15AA2E91, "SERVICE", "Navy Orca"},
    {0x03500964, 0x6B65EAC8, "CAUSES", "Protect Our Parks"},
    {0x00E620DC, 0xF90904E8, "CAUSES", "Don't Crap, It's a Trap"},
    {0xAFCFD9FB, 0x32124B84, "CAUSES", "Do You Believe?"},
    {0xC61CC354, 0x4D99ED48, "CAUSES", "Flock Climate Change"},
    {0x815094FA, 0x8BC6132E, "CAUSES", "You Flush, They Wipe"},
    {0xD3BB4633, 0xD605AB74, "CAUSES", "Hollow Earther"},
    {0xE15DE178, 0x57DC2F1F, "CAUSES", "I Dig the Truth!"},
    {0xD0015209, 0x0C27B964, "CAUSES", "He Must Be Found"},
    {0x17AFF01D, 0xA3B6525C, "CAUSES", "Never Yield"},
    {0x33157173, 0x6BA96BCC, "CAUSES", "Run the Red, White & Blue"},
    {0xF846619D, 0xFCAB9B55, "CAUSES", "We Are Not Alone"},
    {0x3C84AF56, 0xB93E905A, "CAUSES", "Mark of the Beast"},
    {0x252ADDA2, 0x75782114, "CAUSES", "American Rifle Membership"},
    {0xB237FA35, 0xAAA1F969, "CAUSES", "Donate Blood, Save Lives"},
    {0xA19EC4DE, 0x20E85860, "CAUSES", "Manifest Yourself"},
    {0x22AA2F37, 0x7EE957D1, "CAUSES", "Palus Dei"},
    {0x80F278ED, 0xA76BEA44, "BRANDS", "Fred's Pictures"},
    {0xB4605BAF, 0x4C9D23AE, "BRANDS", "Giorgio Gallo Red Logo"},
    {0x364A5FA5, 0xB6CBF80A, "BRANDS", "Giorgio Gallo Red"},
    {0x4424FB5A, 0x893E1CEF, "BRANDS", "Giorgio Gallo Black Logo"},
    {0x11D696BE, 0x937F3171, "BRANDS", "Giorgio Gallo Black"},
    {0x7B6669BC, 0xF370F157, "BRANDS", "Giorgio Gallo Glow Logo"},
    {0x2006331D, 0xE59755A4, "BRANDS", "Giorgio Gallo Glow"},
    {0x1ADBA567, 0x0BE4D262, "DEALER", "Gas Saver"},
    {0xFD045399, 0xCA58F196, "DEALER", "Low Mileage"},
    {0xAE973D5D, 0x7D4BBE2C, "DEALER", "Super Value"},
    {0xB72B7C6B, 0xE9C5EE3F, "DEALER", "Well Equipped"},
    {0x4E95F052, 0x0140A7A6, "DEALER", "Budget Friendly"},
    {0xB78DFEB4, 0x735C52AC, "DEALER", "Xtra Clean"},
    {0xDB3E16BD, 0xE23C92E0, "DEALER", "Xtra Low Mileage"},
};

inline const Plate* find(uint32_t item) {
    const auto at = std::find_if(std::begin(kAll), std::end(kAll), [&](const Plate& p) { return item != 0 && (p.car == item || p.bike == item); });
    return at == std::end(kAll) ? nullptr : at;
}

// The shop's plates that are the size for motorcycles. The others are for cars.
inline constexpr uint32_t kShopBikes[] = {
    0xC56E03B4, 0xA89ECA16, 0xB770E7BA, 0x78F898F6, 0xEBABFE73, 0xCE6FC3FB, 0x10AC7437, 0x2A15769B,
    0xF45F0B2F, 0x4C6C3B50, 0x824E7676, 0x908D12F3, 0x0A63869E, 0xF4197D50, 0x6CCE4369, 0x755656EA,
    0x00054D24, 0x4B9EE456, 0x1E4489A2, 0x15A22D8C, 0xC313F6B4, 0xDC8C29A8, 0xEE3ECD0D, 0x8BDD183C,
    0x44E686D3, 0x128EECD0, 0x5F97D291, 0x9E59FA2F, 0xBFDAE213, 0x1AD504F5, 0xEA8C70FB, 0x4FC63242,
    0x5FFA152C, 0x515EC512, 0x42E5A5DD, 0x7420B620, 0xC8035EE2, 0x4CC9B4C5,
};
// 1 for a motorcycle's plate, 0 for a car's, -1 for no plate.
inline int bike_size(uint32_t item, bool plate) {
    if (const Plate* p = find(item)) return p->bike == item;
    if (std::find(std::begin(kShopBikes), std::end(kShopBikes), item) != std::end(kShopBikes)) return 1;
    return plate ? 0 : -1;
}

} // namespace extra_plates
