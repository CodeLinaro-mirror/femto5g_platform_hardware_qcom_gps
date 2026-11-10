/* Copyright (c) 2017-2021 The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 *       copyright notice, this list of conditions and the following
 *       disclaimer in the documentation and/or other materials provided
 *       with the distribution.
 *     * Neither the name of The Linux Foundation nor the names of its
 *       contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Changes from Qualcomm Technologies, Inc. are provided under the following license:
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */
#ifndef LOCATION_INTERFACE_H
#define LOCATION_INTERFACE_H

#include <LocationAPI.h>
#include <gps_extended_c.h>
#include <functional>

/* Used for callback to deliver GNSS energy consumed */
/** @fn
    @brief Used by query API that retrieves energy consumed by
           modem GNSS engine.

    @param gnssEnergyConsumedFromFirstBoot:
            Energy consumed by the GNSS engine since the first bootup
            in units of 0.1 milli watt seconds.
            A value of 0xffffffffffffffff indicates an invalid reading.
*/
typedef std::function<void(
    uint64_t gnssEnergyConsumedFromFirstBoot
)> GnssEnergyConsumedCallback;

typedef void (*removeClientCompleteCallback)(LocationAPI* client);

struct GnssInterface {
    // Both LE and Android
    void (*initialize)(void);
    void (*addClient)(LocationAPI* client, const LocationCallbacks& callbacks);
    void (*removeClient)(LocationAPI* client, removeClientCompleteCallback rmClientCb);
    void (*requestCapabilities)(LocationAPI* client);
    uint32_t (*startTracking)(LocationAPI* client, const TrackingOptions&);
    void (*updateTrackingOptions)(LocationAPI* client, uint32_t id, const TrackingOptions&);
    void (*stopTracking)(LocationAPI* client, uint32_t id);
    void (*setControlCallbacks)(LocationControlCallbacks& controlCallbacks);
    uint32_t (*enable)(LocationTechnologyType techType);
    void (*disable)(uint32_t id);
    uint32_t* (*gnssUpdateConfig)(const GnssConfig& config);
    uint32_t* (*gnssGetConfig)(GnssConfigFlagsMask config);
    uint32_t (*gnssDeleteAidingData)(const GnssAidingData& data);
    void (*injectLocation)(double latitude, double longitude, float accuracy);
    void (*agpsInit)(const AgpsCbInfo& cbInfo);
    void (*updateConnectionStatus)(bool connected, int8_t type, bool roaming,
                                   NetworkHandle networkHandle, const std::string& apn);
    void (*odcpiInit)(const odcpiRequestCallback& callback, OdcpiPrioritytype priority,
           OdcpiCallbackTypeMask typeMask);
    void (*deRegisterOdcpi)(OdcpiPrioritytype priority, OdcpiCallbackTypeMask typeMask);
    void (*odcpiInject)(const Location& location);
    uint32_t (*configRobustLocation)(bool enable, bool enableForE911);
    uint32_t (*gnssGetXtraStatus)();
    uint32_t (*configMerkleTree) (const char * merkleTreeConfigBuffer, int bufferLength);
    uint32_t (*configOsnmaEnablement) (bool enable);
    void (*getGnssEnergyConsumed)(GnssEnergyConsumedCallback energyConsumedCb);
    void (*updateSystemPowerState)(PowerStateType systemPowerState);
    uint32_t (*gnssRegisterXtraStatusUpdate)(bool registerUpdate);
    uint32_t (*configureUserConsentForXtra) (const bool xtraUserConsent);
    void (*setDebugSessionStatus)(bool debugSessionStatus);
    uint32_t (*getNavMsgAuthStatus) (GnssSvType svType);

#ifdef USE_GLIB
    // Only LE
    uint32_t (*setConstrainedTunc) (bool enable, float tuncConstraint, uint32_t energyBudget);
    uint32_t (*setPositionAssistedClockEstimator) (bool enable);
    uint32_t (*gnssUpdateSvConfig)(const GnssSvTypeConfig& constellationEnablementConfig,
                                   const GnssSvIdConfig&   blacklistSvConfig);
    uint32_t (*configLeverArm)(const LeverArmConfigInfo& configInfo);
    uint32_t (*configMinGpsWeek)(uint16_t minGpsWeek);
    uint32_t (*configDeadReckoningEngineParams)(const DeadReckoningEngineConfig& dreConfig);
    uint32_t (*gnssUpdateSecondaryBandConfig)(const GnssSvTypeConfig& secondaryBandConfig);
    uint32_t (*gnssGetSecondaryBandConfig)();
    uint32_t (*configEngineRunState)(PositioningEngineMask engType,
                                     LocEngineRunState engState);
    uint32_t (*configOutputNmeaTypes)(GnssNmeaTypesMask enabledNmeaTypes,
                                      GnssGeodeticDatumType nmeaDatumType,
                                      LocReqEngineTypeMask locReqEngTypeMask);
    uint32_t (*setOptInStatus)(bool userConsent);
    uint32_t (*configEngineIntegrityRisk)(PositioningEngineMask engineType, uint32_t integrityRisk);
    uint32_t (*configXtraParams) (bool enable, const XtraConfigParams& configParams);
    uint32_t (*gnssInjectMmfData) (const GnssMapMatchedData& data);
    void     (*updateMccMnc)(std::string& mccmncCountry);
#elif defined(_ANDROID_) // ANDROID
    // Only Android
    void (*nfwInit)(const NfwCbInfo& cbInfo);
    bool (*measCorrInit)(const measCorrSetCapabilitiesCallback setCapabilitiesCb);
    void (*gnssUpdateXtraThrottle)(const bool enabled);
    void (*agpsDataConnOpen)(AGpsExtType agpsType, const char* apnName, int apnLen, int ipType);
    void (*agpsDataConnClosed)(AGpsExtType agpsType);
    void (*agpsDataConnFailed)(AGpsExtType agpsType);
    void (*getDebugReport)(GnssDebugReport& report);
    void (*enableNfwLocationAccess)(const std::vector<std::string>& enabledNfws);
    void (*updateBatteryStatus)(bool charging);
    bool (*measCorrSetCorrections)(const GnssMeasurementCorrections& gnssMeasCorr);
    uint32_t (*getAntennaInfo)(AntennaInfoCallback* antennaInfoCallback);
    void (*updateNTRIPGGAConsent)(bool consentAccepted);
    void (*enablePPENtripStream)(const GnssNtripConnectionParams& params, bool enableRTKEngine);
    void (*disablePPENtripStream)();
    void (*powerIndicationInit)(const powerIndicationCb powerIndicationCallback);
    void (*powerIndicationRequest)();
    void (*setAddressRequestCb)(std::function<void(const Location&)> addressRequestCb);
    void (*injectLocationAndAddr)(const Location& location, const GnssCivicAddress& addr);
    void (*set3rdPartyNtnCapability)(bool isCapable);
    void (*getNtnConfigSignalMask)();
    void (*setNtnConfigSignalMask)(GnssSignalTypeMask gpsSignalTypeConfigMask);
    void (*injectSuplCert)(int32_t suplCertId, const std::vector<uint8_t>& suplCertData);
    void (*setPreferredConstellation)(GnssSvType type);
    int32_t (*dump)(int fd, const char** args, uint32_t numArgs);
#endif // USE_GLIB
};

struct BatchingInterface {
    void (*initialize)(void);
    void (*addClient)(LocationAPI* client, const LocationCallbacks& callbacks);
    void (*removeClient)(LocationAPI* client, removeClientCompleteCallback rmClientCb);
    void (*requestCapabilities)(LocationAPI* client);
    uint32_t (*startBatching)(LocationAPI* client, const BatchingOptions&);
    void (*stopBatching)(LocationAPI* client, uint32_t id);
    void (*updateBatchingOptions)(LocationAPI* client, uint32_t id, const BatchingOptions&);
    void (*getBatchedLocations)(LocationAPI* client, uint32_t id, size_t count);
    int32_t (*getBatchSize)(LocationAPI* client);
    void (*updateSystemPowerState)(PowerStateType systemPowerState);
};

struct GeofenceInterface {
    void (*initialize)(void);
    void (*addClient)(LocationAPI* client, const LocationCallbacks& callbacks);
    void (*removeClient)(LocationAPI* client, removeClientCompleteCallback rmClientCb);
    void (*requestCapabilities)(LocationAPI* client);
    uint32_t* (*addGeofences)(LocationAPI* client, size_t count, GeofenceOption*, GeofenceInfo*);
    void (*removeGeofences)(LocationAPI* client, size_t count, uint32_t* ids);
    void (*modifyGeofences)(LocationAPI* client, size_t count, uint32_t* ids,
                            GeofenceOption* options);
    void (*pauseGeofences)(LocationAPI* client, size_t count, uint32_t* ids);
    void (*resumeGeofences)(LocationAPI* client, size_t count, uint32_t* ids);
    void (*updateSystemPowerState)(PowerStateType systemPowerState);
};

#endif /* LOCATION_INTERFACE_H */
