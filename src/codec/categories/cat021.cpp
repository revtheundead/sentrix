// SPDX-License-Identifier: MIT
// SENTRIX - Category 021 Codec Implementation
// ADS-B Target Reports, Edition 2.4

#include <sentrix/codec/categories/cat021.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix::codec::cat021 {

namespace {
    logging::CategoryLogger log("cat021");
}

// ============================================================================
// Cat021Codec Implementation
// ============================================================================

Cat021Codec::Cat021Codec() {
    initializeItemDefs();
}

void Cat021Codec::initializeItemDefs() {
    // CAT021 UAP v2.4 defines 50 FRNs
    item_defs_ = {
        // I021/010 - Data Source Identification (FRN 1)
        DataItemDef{
            .number = di(10),
            .frn = frn(1),
            .name = "Data Source Identification",
            .description = "Identification of the ADS-B station",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I010_Fields,
            .mandatory = true
        },

        // I021/040 - Target Report Descriptor (FRN 2)
        DataItemDef{
            .number = di(40),
            .frn = frn(2),
            .name = "Target Report Descriptor",
            .description = "Type and characteristics of the report",
            .type = DataItemType::Extended,
            .fields = I040_Fields,
            .mandatory = true
        },

        // I021/161 - Track Number (FRN 3)
        DataItemDef{
            .number = di(161),
            .frn = frn(3),
            .name = "Track Number",
            .description = "Unique track identifier",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I161_Fields,
            .mandatory = false
        },

        // I021/015 - Service Identification (FRN 4)
        DataItemDef{
            .number = di(15),
            .frn = frn(4),
            .name = "Service Identification",
            .description = "Service identification",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I015_Fields,
            .mandatory = false
        },

        // I021/071 - Time of Applicability for Position (FRN 5)
        DataItemDef{
            .number = di(71),
            .frn = frn(5),
            .name = "Time of Applicability for Position",
            .description = "Time of applicability of position data",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I071_Fields,
            .mandatory = false
        },

        // I021/130 - Position in WGS-84 (FRN 6)
        DataItemDef{
            .number = di(130),
            .frn = frn(6),
            .name = "Position in WGS-84 Co-ordinates",
            .description = "Position in WGS-84 coordinates",
            .type = DataItemType::Fixed,
            .fixed_size = 6,
            .fields = I130_Fields,
            .mandatory = false
        },

        // I021/131 - High-Resolution Position (FRN 7)
        DataItemDef{
            .number = di(131),
            .frn = frn(7),
            .name = "High-Resolution Position in WGS-84",
            .description = "High-resolution position in WGS-84",
            .type = DataItemType::Fixed,
            .fixed_size = 8,
            .fields = I131_Fields,
            .mandatory = false
        },

        // FRN 8 = FX

        // I021/072 - Time of Applicability for Velocity (FRN 9)
        DataItemDef{
            .number = di(72),
            .frn = frn(9),
            .name = "Time of Applicability for Velocity",
            .description = "Time of applicability of velocity data",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I072_Fields,
            .mandatory = false
        },

        // I021/150 - Air Speed (FRN 10)
        DataItemDef{
            .number = di(150),
            .frn = frn(10),
            .name = "Air Speed",
            .description = "Indicated or Mach air speed",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I150_Fields,
            .mandatory = false
        },

        // I021/151 - True Airspeed (FRN 11)
        DataItemDef{
            .number = di(151),
            .frn = frn(11),
            .name = "True Airspeed",
            .description = "True airspeed",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I151_Fields,
            .mandatory = false
        },

        // I021/080 - Target Address (FRN 12)
        DataItemDef{
            .number = di(80),
            .frn = frn(12),
            .name = "Target Address",
            .description = "24-bit ICAO aircraft address",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I080_Fields,
            .mandatory = false
        },

        // I021/073 - Time of Message Reception for Position (FRN 13)
        DataItemDef{
            .number = di(73),
            .frn = frn(13),
            .name = "Time of Message Reception for Position",
            .description = "Time of reception of position message",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I073_Fields,
            .mandatory = false
        },

        // I021/074 - Time of Message Reception for Position-HP (FRN 14)
        DataItemDef{
            .number = di(74),
            .frn = frn(14),
            .name = "Time of Message Reception for Position-HP",
            .description = "High-precision time for position message",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I074_Fields,
            .mandatory = false
        },

        // I021/075 - Time of Message Reception for Velocity (FRN 15)
        DataItemDef{
            .number = di(75),
            .frn = frn(15),
            .name = "Time of Message Reception for Velocity",
            .description = "Time of reception of velocity message",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I075_Fields,
            .mandatory = false
        },

        // FRN 16 = FX

        // I021/076 - Time of Message Reception for Velocity-HP (FRN 17)
        DataItemDef{
            .number = di(76),
            .frn = frn(17),
            .name = "Time of Message Reception for Velocity-HP",
            .description = "High-precision time for velocity message",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I076_Fields,
            .mandatory = false
        },

        // I021/140 - Geometric Height (FRN 18)
        DataItemDef{
            .number = di(140),
            .frn = frn(18),
            .name = "Geometric Height",
            .description = "Geometric height above WGS-84 ellipsoid",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I140_Fields,
            .mandatory = false
        },

        // I021/090 - Quality Indicators (FRN 19)
        DataItemDef{
            .number = di(90),
            .frn = frn(19),
            .name = "Quality Indicators",
            .description = "ADS-B quality indicators",
            .type = DataItemType::Extended,
            .fields = I090_Fields,
            .mandatory = false
        },

        // I021/210 - MOPS Version (FRN 20)
        DataItemDef{
            .number = di(210),
            .frn = frn(20),
            .name = "MOPS Version",
            .description = "MOPS version and link technology",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I210_Fields,
            .mandatory = false
        },

        // I021/070 - Mode 3/A Code (FRN 21)
        DataItemDef{
            .number = di(70),
            .frn = frn(21),
            .name = "Mode 3/A Code",
            .description = "Mode-3/A code in octal representation",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I070_Fields,
            .mandatory = false
        },

        // I021/230 - Roll Angle (FRN 22)
        DataItemDef{
            .number = di(230),
            .frn = frn(22),
            .name = "Roll Angle",
            .description = "Aircraft roll angle",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I230_Fields,
            .mandatory = false
        },

        // I021/145 - Flight Level (FRN 23)
        DataItemDef{
            .number = di(145),
            .frn = frn(23),
            .name = "Flight Level",
            .description = "Flight level in binary",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I145_Fields,
            .mandatory = false
        },

        // FRN 24 = FX

        // I021/152 - Magnetic Heading (FRN 25)
        DataItemDef{
            .number = di(152),
            .frn = frn(25),
            .name = "Magnetic Heading",
            .description = "Magnetic heading",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I152_Fields,
            .mandatory = false
        },

        // I021/200 - Target Status (FRN 26)
        DataItemDef{
            .number = di(200),
            .frn = frn(26),
            .name = "Target Status",
            .description = "Target status information",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I200_Fields,
            .mandatory = false
        },

        // I021/155 - Barometric Vertical Rate (FRN 27)
        DataItemDef{
            .number = di(155),
            .frn = frn(27),
            .name = "Barometric Vertical Rate",
            .description = "Barometric vertical rate",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I155_Fields,
            .mandatory = false
        },

        // I021/157 - Geometric Vertical Rate (FRN 28)
        DataItemDef{
            .number = di(157),
            .frn = frn(28),
            .name = "Geometric Vertical Rate",
            .description = "Geometric vertical rate",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I157_Fields,
            .mandatory = false
        },

        // I021/160 - Airborne Ground Vector (FRN 29)
        DataItemDef{
            .number = di(160),
            .frn = frn(29),
            .name = "Airborne Ground Vector",
            .description = "Ground speed and track angle",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I160_Fields,
            .mandatory = false
        },

        // I021/165 - Track Angle Rate (FRN 30)
        DataItemDef{
            .number = di(165),
            .frn = frn(30),
            .name = "Track Angle Rate",
            .description = "Rate of turn",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I165_Fields,
            .mandatory = false
        },

        // I021/077 - Time of Report Transmission (FRN 31)
        DataItemDef{
            .number = di(77),
            .frn = frn(31),
            .name = "Time of ASTERIX Report Transmission",
            .description = "Time when report was transmitted",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I077_Fields,
            .mandatory = false
        },

        // FRN 32 = FX

        // I021/170 - Target Identification (FRN 33)
        DataItemDef{
            .number = di(170),
            .frn = frn(33),
            .name = "Target Identification",
            .description = "Aircraft callsign",
            .type = DataItemType::Fixed,
            .fixed_size = 6,
            .fields = I170_Fields,
            .mandatory = false
        },

        // I021/020 - Emitter Category (FRN 34)
        DataItemDef{
            .number = di(20),
            .frn = frn(34),
            .name = "Emitter Category",
            .description = "Aircraft emitter category",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I020_Fields,
            .mandatory = false
        },

        // I021/220 - Met Information (FRN 35)
        DataItemDef{
            .number = di(220),
            .frn = frn(35),
            .name = "Met Information",
            .description = "Meteorological information",
            .type = DataItemType::Compound,
            .sub_items = I220_SubItems,
            .mandatory = false
        },

        // I021/146 - Selected Altitude (FRN 36)
        DataItemDef{
            .number = di(146),
            .frn = frn(36),
            .name = "Selected Altitude",
            .description = "Selected altitude from aircraft",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I146_Fields,
            .mandatory = false
        },

        // I021/148 - Final State Selected Altitude (FRN 37)
        DataItemDef{
            .number = di(148),
            .frn = frn(37),
            .name = "Final State Selected Altitude",
            .description = "Final state selected altitude",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I148_Fields,
            .mandatory = false
        },

        // I021/110 - Trajectory Intent (FRN 38)
        DataItemDef{
            .number = di(110),
            .frn = frn(38),
            .name = "Trajectory Intent",
            .description = "Trajectory intent data",
            .type = DataItemType::Compound,
            .sub_items = I110_SubItems,
            .mandatory = false
        },

        // I021/016 - Service Management (FRN 39)
        DataItemDef{
            .number = di(16),
            .frn = frn(39),
            .name = "Service Management",
            .description = "Service management data",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .mandatory = false
        },

        // FRN 40 = FX

        // I021/008 - Aircraft Operational Status (FRN 41)
        DataItemDef{
            .number = di(8),
            .frn = frn(41),
            .name = "Aircraft Operational Status",
            .description = "Operational status of aircraft",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .mandatory = false
        },

        // I021/271 - Surface Capabilities (FRN 42)
        DataItemDef{
            .number = di(271),
            .frn = frn(42),
            .name = "Surface Capabilities and Characteristics",
            .description = "Surface movement capabilities",
            .type = DataItemType::Extended,
            .fields = I271_Fields,
            .mandatory = false
        },

        // I021/132 - Message Amplitude (FRN 43)
        DataItemDef{
            .number = di(132),
            .frn = frn(43),
            .name = "Message Amplitude",
            .description = "Received signal amplitude",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I132_Fields,
            .mandatory = false
        },

        // I021/250 - Mode S MB Data (FRN 44)
        DataItemDef{
            .number = di(250),
            .frn = frn(44),
            .name = "Mode S MB Data",
            .description = "Mode S Comm-B data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = I250_Fields,
            .mandatory = false
        },

        // I021/260 - ACAS Resolution Advisory (FRN 45)
        DataItemDef{
            .number = di(260),
            .frn = frn(45),
            .name = "ACAS Resolution Advisory Report",
            .description = "ACAS RA information",
            .type = DataItemType::Fixed,
            .fixed_size = 7,
            .fields = I260_Fields,
            .mandatory = false
        },

        // I021/400 - Receiver ID (FRN 46)
        DataItemDef{
            .number = di(400),
            .frn = frn(46),
            .name = "Receiver ID",
            .description = "Receiver identification",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I400_Fields,
            .mandatory = false
        },

        // I021/295 - Data Ages (FRN 47)
        DataItemDef{
            .number = di(295),
            .frn = frn(47),
            .name = "Data Ages",
            .description = "Ages of data items",
            .type = DataItemType::Compound,
            .sub_items = I295_SubItems,
            .mandatory = false
        },

        // FRN 48 = FX

        // RE - Reserved Expansion Field (FRN 49)
        DataItemDef{
            .number = di(1),
            .frn = frn(49),
            .name = "Reserved Expansion Field",
            .description = "Reserved for future expansion",
            .type = DataItemType::Explicit,
            .mandatory = false
        },

        // SP - Special Purpose Field (FRN 50)
        DataItemDef{
            .number = di(0),
            .frn = frn(50),
            .name = "Special Purpose Field",
            .description = "Reserved for special use",
            .type = DataItemType::Explicit,
            .mandatory = false
        }
    };
}

Result<void> Cat021Codec::postDecode(Message& /*message*/, ParseContext& /*ctx*/) const {
    // All field extraction is now handled by the field definitions
    // MODE3A is properly defined in I070_Fields at bit_offset 4, size 12
    return {};
}

// ============================================================================
// Helper Functions
// ============================================================================

namespace helpers {

Result<Cat021Data> extractCat021Data(const Message& msg) {
    if (value(msg.category()) != 21) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            "Message is not CAT021"));
    }

    Cat021Data data{};

    // Data Source (required)
    if (auto ds = msg.dataSourceId()) {
        data.data_source = *ds;
    }

    // Target Address (ICAO 24-bit)
    if (auto* di080 = msg.getItem(di(80))) {
        if (auto ta = di080->get<uint64_t>("TA")) {
            data.icao_address = static_cast<uint32_t>(*ta);
        }
    }

    // Target Identification (Callsign)
    if (auto* di170 = msg.getItem(di(170))) {
        if (auto tid = di170->get<std::string>("TID")) {
            data.callsign = *tid;
        }
    }

    // Mode-3/A Code
    if (auto* di070 = msg.getItem(di(70))) {
        Mode3ACode code;
        if (auto val = di070->get<uint64_t>("MODE3A")) {
            code.code = static_cast<uint16_t>(*val);
        }
        data.mode3a = code;
    }

    // Track Number
    if (auto* di161 = msg.getItem(di(161))) {
        if (auto tn = di161->get<uint64_t>("TN")) {
            data.track_number = static_cast<uint16_t>(*tn);
        }
    }

    // Position (WGS-84)
    if (auto* di130 = msg.getItem(di(130))) {
        if (auto lat = di130->get<double>("LAT")) {
            if (auto lon = di130->get<double>("LON")) {
                data.position = WGS84Position{*lat, *lon};
            }
        }
    }

    // High-Resolution Position
    if (auto* di131 = msg.getItem(di(131))) {
        if (auto lat = di131->get<double>("LAT")) {
            if (auto lon = di131->get<double>("LON")) {
                data.position_high_res = WGS84Position{*lat, *lon};
            }
        }
    }

    // Geometric Height
    if (auto* di140 = msg.getItem(di(140))) {
        if (auto gh = di140->get<double>("GH")) {
            data.geometric_height = *gh;
        }
    }

    // Flight Level
    if (auto* di145 = msg.getItem(di(145))) {
        if (auto fl = di145->get<double>("FL")) {
            data.flight_level = *fl;
        }
    }

    // Magnetic Heading
    if (auto* di152 = msg.getItem(di(152))) {
        if (auto mh = di152->get<double>("MH")) {
            data.magnetic_heading = *mh;
        }
    }

    // Ground Vector
    if (auto* di160 = msg.getItem(di(160))) {
        if (auto gs = di160->get<double>("GS")) {
            data.ground_speed = *gs;
        }
        if (auto ta = di160->get<double>("TA")) {
            data.track_angle = *ta;
        }
    }

    // Barometric Vertical Rate
    if (auto* di155 = msg.getItem(di(155))) {
        if (auto bvr = di155->get<double>("BVR")) {
            data.baro_vertical_rate = *bvr;
        }
    }

    // Geometric Vertical Rate
    if (auto* di157 = msg.getItem(di(157))) {
        if (auto gvr = di157->get<double>("GVR")) {
            data.geo_vertical_rate = *gvr;
        }
    }

    // Roll Angle
    if (auto* di230 = msg.getItem(di(230))) {
        if (auto ra = di230->get<double>("RA")) {
            data.roll_angle = *ra;
        }
    }

    // Receiver ID
    if (auto* di400 = msg.getItem(di(400))) {
        if (auto rid = di400->get<uint64_t>("RID")) {
            data.receiver_id = static_cast<uint8_t>(*rid);
        }
    }

    return data;
}

} // namespace helpers

// ============================================================================
// Auto-registration
// ============================================================================

SENTRIX_REGISTER_CODEC(Cat021Codec)

} // namespace sentrix::codec::cat021
