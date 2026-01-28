// SPDX-License-Identifier: MIT
// SENTRIX - Category 007 Codec Implementation
// Transmission of Directed Interrogation Messages, Edition 1.12
// Based on EUROCONTROL-SPEC-0149-21

#include <sentrix/codec/categories/cat007.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix::codec::cat007 {

namespace {
    logging::CategoryLogger log("cat007");
}

// ============================================================================
// Cat007Codec Implementation
// ============================================================================

Cat007Codec::Cat007Codec() {
    initializeItemDefs();
}

void Cat007Codec::initializeItemDefs() {
    // CAT007 Downlink UAP (for message types 0-4)
    // Note: This implementation uses the Downlink UAP as the primary UAP
    // The Uplink UAP has different FRN assignments but shares many data items

    item_defs_ = {
        // I007/010 - Data Source Identifier (FRN 1)
        DataItemDef{
            .number = di(10),
            .frn = frn(1),
            .name = "Data Source Identifier",
            .description = "Identification of the radar station",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I010_Fields,
            .mandatory = true
        },

        // I007/025 - Data Destination Identifier (FRN 2)
        DataItemDef{
            .number = di(25),
            .frn = frn(2),
            .name = "Data Destination Identifier",
            .description = "Identification of the destination system",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I025_Fields,
            .mandatory = true
        },

        // I007/410 - Directed Interrogation Message Type (FRN 3)
        DataItemDef{
            .number = di(410),
            .frn = frn(3),
            .name = "Directed Interrogation Message Type",
            .description = "Type of DI message (determines UAP)",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I410_Fields,
            .mandatory = true
        },

        // I007/140 - Time of Day (FRN 4)
        DataItemDef{
            .number = di(140),
            .frn = frn(4),
            .name = "Time of Day",
            .description = "Absolute time stamping (LSB=1/128 s)",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I140_Fields,
            .mandatory = true
        },

        // I007/400 - Directed Interrogation Request Number (FRN 5)
        DataItemDef{
            .number = di(400),
            .frn = frn(5),
            .name = "Directed Interrogation Request Number",
            .description = "Request number and priority",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I400_Fields,
            .mandatory = true
        },

        // I007/020 - Target Report Type and Capabilities (FRN 6)
        DataItemDef{
            .number = di(20),
            .frn = frn(6),
            .name = "Target Report Type and Capabilities",
            .description = "Type and characteristics of the target report",
            .type = DataItemType::Extended,
            .fields = I020_Fields,
            .mandatory = true
        },

        // I007/040 - Measured Position (Polar) (FRN 7)
        DataItemDef{
            .number = di(40),
            .frn = frn(7),
            .name = "Measured Position in Polar Coordinates",
            .description = "Position in polar coordinates (RHO, THETA)",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I040_Fields,
            .mandatory = true
        },

        // FRN 8 = FX (extension indicator)

        // I007/070 - Mode-3/A Code (FRN 8)
        DataItemDef{
            .number = di(70),
            .frn = frn(8),
            .name = "Mode-3/A Code in Octal Representation",
            .description = "Mode-3/A code",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I070_Fields,
            .mandatory = false
        },

        // I007/090 - Flight Level (FRN 9)
        DataItemDef{
            .number = di(90),
            .frn = frn(9),
            .name = "Flight Level in Binary Representation",
            .description = "Flight Level (LSB=1/4 FL)",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I090_Fields,
            .mandatory = false
        },

        // I007/130 - Radar Plot Characteristics (FRN 10)
        DataItemDef{
            .number = di(130),
            .frn = frn(10),
            .name = "Radar Plot Characteristics",
            .description = "Additional radar characteristics",
            .type = DataItemType::Compound,
            .sub_items = I130_SubItems,
            .mandatory = false
        },

        // I007/220 - Aircraft Address (FRN 11)
        DataItemDef{
            .number = di(220),
            .frn = frn(11),
            .name = "Aircraft Address",
            .description = "24-bit ICAO aircraft address",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I220_Fields,
            .mandatory = false
        },

        // I007/240 - Aircraft Identification (FRN 12)
        DataItemDef{
            .number = di(240),
            .frn = frn(12),
            .name = "Aircraft Identification",
            .description = "Aircraft identification (callsign)",
            .type = DataItemType::Fixed,
            .fixed_size = 6,
            .fields = I240_Fields,
            .mandatory = false
        },

        // I007/250 - Mode S MB Data (FRN 13)
        DataItemDef{
            .number = di(250),
            .frn = frn(13),
            .name = "Mode S MB Data",
            .description = "Mode S Comm-B data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = I250_Fields,
            .mandatory = false
        },

        // I007/161 - Track Number (FRN 14)
        DataItemDef{
            .number = di(161),
            .frn = frn(14),
            .name = "Track Number",
            .description = "Unique track number",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I161_Fields,
            .mandatory = false
        },

        // FRN 15 = FX (extension indicator)

        // I007/042 - Calculated Position (Cartesian) (FRN 15)
        DataItemDef{
            .number = di(42),
            .frn = frn(15),
            .name = "Calculated Position in Cartesian Coordinates",
            .description = "Position in Cartesian coordinates (X, Y)",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I042_Fields,
            .mandatory = false
        },

        // I007/200 - Track Velocity (Polar) (FRN 16)
        DataItemDef{
            .number = di(200),
            .frn = frn(16),
            .name = "Track Velocity in Polar Coordinates",
            .description = "Calculated track velocity (ground speed, heading)",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I200_Fields,
            .mandatory = false
        },

        // I007/170 - Track Status (FRN 17)
        DataItemDef{
            .number = di(170),
            .frn = frn(17),
            .name = "Track Status",
            .description = "Status of the track",
            .type = DataItemType::Extended,
            .fields = I170_Fields,
            .mandatory = false
        },

        // I007/210 - Track Quality (FRN 18)
        DataItemDef{
            .number = di(210),
            .frn = frn(18),
            .name = "Track Quality",
            .description = "Track quality indicators (SIGX, SIGY, SIGV, SIGH)",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I210_Fields,
            .mandatory = false
        },

        // I007/030 - Warning/Error Conditions (FRN 19)
        DataItemDef{
            .number = di(30),
            .frn = frn(19),
            .name = "Warning/Error Conditions",
            .description = "Warning/Error conditions detected",
            .type = DataItemType::Extended,
            .fields = I030_Fields,
            .mandatory = false
        },

        // I007/080 - Mode-3/A Code Confidence (FRN 20)
        DataItemDef{
            .number = di(80),
            .frn = frn(20),
            .name = "Mode-3/A Code Confidence Indicator",
            .description = "Confidence level for Mode-3/A code",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I080_Fields,
            .mandatory = false
        },

        // I007/100 - Mode-C Code and Confidence (FRN 21)
        DataItemDef{
            .number = di(100),
            .frn = frn(21),
            .name = "Mode-C Code and Confidence Indicator",
            .description = "Mode-C code and confidence",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I100_Fields,
            .mandatory = false
        },

        // FRN 22 = FX (extension indicator)

        // I007/110 - Height Measured by 3D Radar (FRN 22)
        DataItemDef{
            .number = di(110),
            .frn = frn(22),
            .name = "Height Measured by 3D Radar",
            .description = "3D Height (LSB=25 ft)",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I110_Fields,
            .mandatory = false
        },

        // I007/120 - Radial Doppler Speed (FRN 23)
        DataItemDef{
            .number = di(120),
            .frn = frn(23),
            .name = "Radial Doppler Speed",
            .description = "Radial component of ground speed",
            .type = DataItemType::Compound,
            .sub_items = I120_SubItems,
            .mandatory = false
        },

        // I007/230 - Communications/ACAS Capability (FRN 24)
        DataItemDef{
            .number = di(230),
            .frn = frn(24),
            .name = "Communications/ACAS Capability and Flight Status",
            .description = "Communications capability and flight status",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I230_Fields,
            .mandatory = false
        },

        // I007/260 - ACAS Resolution Advisory (FRN 25)
        DataItemDef{
            .number = di(260),
            .frn = frn(25),
            .name = "ACAS Resolution Advisory Report",
            .description = "ACAS RA information",
            .type = DataItemType::Fixed,
            .fixed_size = 7,
            .fields = I260_Fields,
            .mandatory = false
        },

        // I007/055 - Mode-1 Code (FRN 26)
        DataItemDef{
            .number = di(55),
            .frn = frn(26),
            .name = "Mode-1 Code in Octal Representation",
            .description = "Mode-1 code",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I055_Fields,
            .mandatory = false
        },

        // I007/050 - Mode-2 Code (FRN 27)
        DataItemDef{
            .number = di(50),
            .frn = frn(27),
            .name = "Mode-2 Code in Octal Representation",
            .description = "Mode-2 code",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I050_Fields,
            .mandatory = false
        },

        // I007/065 - Mode-1 Code Confidence (FRN 28)
        DataItemDef{
            .number = di(65),
            .frn = frn(28),
            .name = "Mode-1 Code Confidence Indicator",
            .description = "Mode-1 code confidence",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I065_Fields,
            .mandatory = false
        },

        // FRN 29 = FX (extension indicator)

        // I007/060 - Mode-2 Code Confidence (FRN 29)
        DataItemDef{
            .number = di(60),
            .frn = frn(29),
            .name = "Mode-2 Code Confidence Indicator",
            .description = "Mode-2 code confidence",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I060_Fields,
            .mandatory = false
        },

        // I007/450 - Directed Interrogation Result (FRN 30)
        DataItemDef{
            .number = di(450),
            .frn = frn(30),
            .name = "Directed Interrogation Result",
            .description = "Result of directed interrogation",
            .type = DataItemType::Compound,
            .sub_items = I450_SubItems,
            .mandatory = false
        },

        // I007/085 - Mode 5/Extended Mode 1/X-Pulse (FRN 31)
        // Note: This is a compound item, simplified here
        DataItemDef{
            .number = di(85),
            .frn = frn(31),
            .name = "Mode 5/Extended Mode 1/X-Pulse",
            .description = "Extended mode information",
            .type = DataItemType::Compound,
            .mandatory = false
        },

        // FRN 32-33 = Spare

        // SP - Special Purpose Field (FRN 34)
        DataItemDef{
            .number = di(0),
            .frn = frn(34),
            .name = "Special Purpose Field",
            .description = "Reserved for special use",
            .type = DataItemType::Explicit,
            .mandatory = false
        },

        // RE - Reserved Expansion Field (FRN 35)
        DataItemDef{
            .number = di(1),
            .frn = frn(35),
            .name = "Reserved Expansion Field",
            .description = "Reserved for future expansion",
            .type = DataItemType::Explicit,
            .mandatory = false
        }
    };
}

Result<void> Cat007Codec::postDecode(Message& /*message*/, ParseContext& /*ctx*/) const {
    // All field extraction is handled by field definitions
    return {};
}

// ============================================================================
// Helper Functions
// ============================================================================

namespace helpers {

Result<Cat007Data> extractCat007Data(const Message& msg) {
    if (value(msg.category()) != 7) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            "Message is not CAT007"));
    }

    Cat007Data data{};

    // Data Source (required)
    if (auto ds = msg.dataSourceId()) {
        data.data_source = *ds;
    }

    // Data Destination
    if (auto* di025 = msg.getItem(di(25))) {
        if (auto sac = di025->get<uint64_t>("SAC")) {
            if (auto sic = di025->get<uint64_t>("SIC")) {
                data.data_destination = DataSourceId{
                    static_cast<uint8_t>(*sac),
                    static_cast<uint8_t>(*sic)
                };
            }
        }
    }

    // Message Type
    if (auto* di410 = msg.getItem(di(410))) {
        if (auto mt = di410->get<uint64_t>("MT")) {
            data.message_type = static_cast<MessageType>(*mt);
        }
    }

    // Time of Day
    if (auto* di140 = msg.getItem(di(140))) {
        if (auto tod = di140->get<double>("ToD")) {
            data.time_of_day = *tod;
        }
    }

    // Request Number
    if (auto* di400 = msg.getItem(di(400))) {
        if (auto rn = di400->get<uint64_t>("RN")) {
            data.request_number = static_cast<uint16_t>(*rn);
        }
        if (auto pri = di400->get<bool>("PRI")) {
            data.high_priority = *pri;
        }
    }

    // Measured Position (Polar)
    if (auto* di040 = msg.getItem(di(40))) {
        if (auto rho = di040->get<double>("RHO")) {
            if (auto theta = di040->get<double>("THETA")) {
                data.measured_position = PolarPosition{
                    .rho = *rho,
                    .theta = *theta,
                    .valid = true
                };
            }
        }
    }

    // Calculated Position (Cartesian)
    if (auto* di042 = msg.getItem(di(42))) {
        if (auto x = di042->get<double>("X")) {
            if (auto y = di042->get<double>("Y")) {
                data.calculated_position = CartesianPosition{
                    .x = *x,
                    .y = *y,
                    .valid = true
                };
            }
        }
    }

    // Mode-3/A Code
    if (auto* di070 = msg.getItem(di(70))) {
        Mode3ACode code;
        if (auto val = di070->get<uint64_t>("MODE3A")) {
            code.code = static_cast<uint16_t>(*val);
        }
        if (auto v = di070->get<bool>("V")) {
            code.valid = !*v;  // V=0 means validated
        }
        if (auto g = di070->get<bool>("G")) {
            code.garbled = *g;
        }
        data.mode3a = code;
    }

    // Aircraft Address
    if (auto* di220 = msg.getItem(di(220))) {
        if (auto addr = di220->get<uint64_t>("ADDRESS")) {
            data.aircraft_address = static_cast<uint32_t>(*addr);
        }
    }

    // Aircraft Identification
    if (auto* di240 = msg.getItem(di(240))) {
        if (auto id = di240->get<std::string>("IDENT")) {
            data.aircraft_id = *id;
        }
    }

    // Track Number
    if (auto* di161 = msg.getItem(di(161))) {
        if (auto trn = di161->get<uint64_t>("TRN")) {
            data.track_number = static_cast<uint16_t>(*trn);
        }
    }

    // Flight Level
    if (auto* di090 = msg.getItem(di(90))) {
        if (auto fl = di090->get<double>("FL")) {
            data.flight_level = *fl;
        }
    }

    return data;
}

} // namespace helpers

// ============================================================================
// Auto-registration
// ============================================================================

SENTRIX_REGISTER_CODEC(Cat007Codec)

} // namespace sentrix::codec::cat007
