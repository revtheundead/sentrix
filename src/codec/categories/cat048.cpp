// SPDX-License-Identifier: MIT
// SENTRIX - Category 048 Codec Implementation
// Monoradar Target Reports, Edition 1.23

#include <sentrix/codec/categories/cat048.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix::codec::cat048 {

namespace {
    logging::CategoryLogger log("cat048");
}

// ============================================================================
// Cat048Codec Implementation
// ============================================================================

Cat048Codec::Cat048Codec() {
    initializeItemDefs();
}

void Cat048Codec::initializeItemDefs() {
    // Build the complete list of data item definitions
    // Order here doesn't matter - FRN determines parsing order

    item_defs_ = {
        // I010 - Data Source Identifier (FRN 1)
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

        // I140 - Time of Day (FRN 2)
        DataItemDef{
            .number = di(140),
            .frn = frn(2),
            .name = "Time of Day",
            .description = "Absolute time stamping",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I140_Fields,
            .mandatory = false
        },

        // I020 - Target Report Descriptor (FRN 3)
        DataItemDef{
            .number = di(20),
            .frn = frn(3),
            .name = "Target Report Descriptor",
            .description = "Type and characteristics of the report",
            .type = DataItemType::Extended,
            .fields = I020_Fields,
            .mandatory = true
        },

        // I040 - Measured Position (Polar) (FRN 4)
        DataItemDef{
            .number = di(40),
            .frn = frn(4),
            .name = "Measured Position in Polar Coordinates",
            .description = "Measured position of a target in polar coordinates",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I040_Fields,
            .mandatory = false
        },

        // I070 - Mode-3/A Code (FRN 5)
        DataItemDef{
            .number = di(70),
            .frn = frn(5),
            .name = "Mode-3/A Code in Octal Representation",
            .description = "Mode-3/A code converted into octal",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I070_Fields,
            .mandatory = false
        },

        // I090 - Flight Level (FRN 6)
        DataItemDef{
            .number = di(90),
            .frn = frn(6),
            .name = "Flight Level in Binary Representation",
            .description = "Flight Level in binary representation",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I090_Fields,
            .mandatory = false
        },

        // I130 - Radar Plot Characteristics (FRN 7)
        DataItemDef{
            .number = di(130),
            .frn = frn(7),
            .name = "Radar Plot Characteristics",
            .description = "Additional radar characteristics",
            .type = DataItemType::Compound,
            .sub_items = I130_SubItems,
            .mandatory = false
        },

        // I220 - Aircraft Address (FRN 8)
        DataItemDef{
            .number = di(220),
            .frn = frn(8),
            .name = "Aircraft Address",
            .description = "24-bit ICAO aircraft address",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = I220_Fields,
            .mandatory = false
        },

        // I240 - Aircraft Identification (FRN 9)
        DataItemDef{
            .number = di(240),
            .frn = frn(9),
            .name = "Aircraft Identification",
            .description = "Aircraft identification (callsign)",
            .type = DataItemType::Fixed,
            .fixed_size = 6,
            .fields = I240_Fields,
            .mandatory = false
        },

        // I250 - Mode S MB Data (FRN 10)
        DataItemDef{
            .number = di(250),
            .frn = frn(10),
            .name = "Mode S MB Data",
            .description = "Mode S Comm-B data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = I250_Fields,
            .mandatory = false
        },

        // I161 - Track Number (FRN 11)
        DataItemDef{
            .number = di(161),
            .frn = frn(11),
            .name = "Track Number",
            .description = "Unique track number",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I161_Fields,
            .mandatory = false
        },

        // I042 - Calculated Position (Cartesian) (FRN 12)
        DataItemDef{
            .number = di(42),
            .frn = frn(12),
            .name = "Calculated Position in Cartesian Coordinates",
            .description = "Calculated position in Cartesian coordinates",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I042_Fields,
            .mandatory = false
        },

        // I200 - Calculated Track Velocity (FRN 13)
        DataItemDef{
            .number = di(200),
            .frn = frn(13),
            .name = "Calculated Track Velocity in Polar Coordinates",
            .description = "Calculated track velocity",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I200_Fields,
            .mandatory = false
        },

        // I170 - Track Status (FRN 14)
        DataItemDef{
            .number = di(170),
            .frn = frn(14),
            .name = "Track Status",
            .description = "Status of the track",
            .type = DataItemType::Extended,
            .fields = I170_Fields,
            .mandatory = false
        },

        // I210 - Track Quality (FRN 15)
        DataItemDef{
            .number = di(210),
            .frn = frn(15),
            .name = "Track Quality",
            .description = "Track quality indicators (SIGX, SIGY, SIGV, SIGH)",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I210_Fields,
            .mandatory = false
        },

        // I030 - Warning/Error Conditions (FRN 16)
        DataItemDef{
            .number = di(30),
            .frn = frn(16),
            .name = "Warning/Error Conditions",
            .description = "Warning/Error conditions detected",
            .type = DataItemType::Extended,
            .fields = I030_Fields,
            .mandatory = false
        },

        // I080 - Mode-3/A Code Confidence (FRN 17)
        DataItemDef{
            .number = di(80),
            .frn = frn(17),
            .name = "Mode-3/A Code Confidence Indicator",
            .description = "Confidence level for each bit of Mode-3/A code",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I080_Fields,
            .mandatory = false
        },

        // I100 - Mode-C Code and Confidence (FRN 18)
        DataItemDef{
            .number = di(100),
            .frn = frn(18),
            .name = "Mode-C Code and Code Confidence Indicator",
            .description = "Mode-C code and confidence indicator",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I100_Fields,
            .mandatory = false
        },

        // I110 - Height Measured by 3D Radar (FRN 19)
        DataItemDef{
            .number = di(110),
            .frn = frn(19),
            .name = "Height Measured by 3D Radar",
            .description = "Height measured by a 3D radar",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I110_Fields,
            .mandatory = false
        },

        // I120 - Radial Doppler Speed (FRN 20)
        DataItemDef{
            .number = di(120),
            .frn = frn(20),
            .name = "Radial Doppler Speed",
            .description = "Radial component of ground speed",
            .type = DataItemType::Compound,
            .sub_items = I120_SubItems,
            .mandatory = false
        },

        // I230 - Communications/ACAS Capability (FRN 21)
        DataItemDef{
            .number = di(230),
            .frn = frn(21),
            .name = "Communications/ACAS Capability and Flight Status",
            .description = "Communications capability and flight status",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I230_Fields,
            .mandatory = false
        },

        // I260 - ACAS Resolution Advisory (FRN 22)
        DataItemDef{
            .number = di(260),
            .frn = frn(22),
            .name = "ACAS Resolution Advisory Report",
            .description = "ACAS RA information",
            .type = DataItemType::Fixed,
            .fixed_size = 7,
            .fields = I260_Fields,
            .mandatory = false
        },

        // I055 - Mode-1 Code (FRN 23)
        DataItemDef{
            .number = di(55),
            .frn = frn(23),
            .name = "Mode-1 Code in Octal Representation",
            .description = "Mode-1 code",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I055_Fields,
            .mandatory = false
        },

        // I050 - Mode-2 Code (FRN 24)
        DataItemDef{
            .number = di(50),
            .frn = frn(24),
            .name = "Mode-2 Code in Octal Representation",
            .description = "Mode-2 code",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I050_Fields,
            .mandatory = false
        },

        // I065 - Mode-1 Code Confidence (FRN 25)
        DataItemDef{
            .number = di(65),
            .frn = frn(25),
            .name = "Mode-1 Code Confidence Indicator",
            .description = "Mode-1 code confidence",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I065_Fields,
            .mandatory = false
        },

        // I060 - Mode-2 Code Confidence (FRN 26)
        DataItemDef{
            .number = di(60),
            .frn = frn(26),
            .name = "Mode-2 Code Confidence Indicator",
            .description = "Mode-2 code confidence",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I060_Fields,
            .mandatory = false
        },

        // SP - Special Purpose Field (FRN 27)
        DataItemDef{
            .number = di(0),  // Convention: SP uses 0
            .frn = frn(27),
            .name = "Special Purpose Field",
            .description = "Reserved for special use",
            .type = DataItemType::Explicit,
            .mandatory = false
        },

        // RE - Reserved Expansion Field (FRN 28)
        DataItemDef{
            .number = di(1),  // Convention: RE uses 1
            .frn = frn(28),
            .name = "Reserved Expansion Field",
            .description = "Reserved for future expansion",
            .type = DataItemType::Explicit,
            .mandatory = false
        }
    };
}

Result<void> Cat048Codec::postDecode(Message& /*message*/, ParseContext& /*ctx*/) const {
    // All field extraction is now handled by the field definitions
    // MODE3A, MODE1, MODE2 codes are properly defined in their respective fields
    return {};
}

// ============================================================================
// Helper Functions
// ============================================================================

namespace helpers {

Result<Cat048Data> extractCat048Data(const Message& msg) {
    if (value(msg.category()) != 48) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            "Message is not CAT048"));
    }

    Cat048Data data{};

    // Data Source (required)
    if (auto ds = msg.dataSourceId()) {
        data.data_source = *ds;
    }

    // Time of Day
    if (auto* di140 = msg.getItem(di(140))) {
        if (auto tod = di140->get<double>("ToD")) {
            data.time_of_day = *tod;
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

    // Flight Level (Mode-C)
    if (auto* di090 = msg.getItem(di(90))) {
        ModeCHeight height;
        if (auto fl = di090->get<double>("FL")) {
            height.flightLevel = static_cast<int16_t>(*fl * 4);  // Convert back to 1/4 FL
        }
        if (auto v = di090->get<bool>("V")) {
            height.valid = !*v;
        }
        if (auto g = di090->get<bool>("G")) {
            height.garbled = *g;
        }
        data.mode_c = height;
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
            data.track_number = TrackNumber{static_cast<uint16_t>(*trn)};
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

    return data;
}

} // namespace helpers

// ============================================================================
// Auto-registration
// ============================================================================

// Register CAT048 codec when the library is loaded
SENTRIX_REGISTER_CODEC(Cat048Codec)

} // namespace sentrix::codec::cat048
