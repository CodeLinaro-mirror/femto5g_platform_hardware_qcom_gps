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
 *     * Neither the name of The Linux Foundation, nor the names of its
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
 *
 */

/*
Changes from Qualcomm Technologies, Inc. are provided under the following license:
Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
SPDX-License-Identifier: BSD-3-Clause-Clear
*/

#ifndef GNSS_ADAPTER_H
#define GNSS_ADAPTER_H

#include <LocAdapterBase.h>
#include <LocContext.h>
#include <SystemStatusOsObserver.h>
#include <EngineHubProxyBase.h>
#include <LocGlinkBase.h>
#include <ILocationAPI.h>
#include <Agps.h>
#include <SystemStatus.h>
#include <XtraSystemStatusObserver.h>
#include <map>
#include <functional>
#include <loc_misc_utils.h>
#include <NativeAgpsHandler.h>
#include <unordered_map>
#include <base_util/nvparam_mgr.h>
#ifdef _ANDROID_
#include <android/binder_ibinder.h>
#endif

#define MAX_URL_LEN 256
#define ODCPI_EXPECTED_INJECTION_TIME_MS 10000
#define DELETE_AIDING_DATA_EXPECTED_TIME_MS 5000
#define ONE_SECOND_IN_MS  1000
#define LOC_WAIT_TIME_MILLI_SEC 400
#define KEEP_WARM_RETRY_TIMEOUT_MS 60000

class GnssAdapter;

using namespace qc_loc_fw;
using namespace loc_core;
typedef std::map<LocationSessionKey, TrackingOptions> TrackingOptionsMap;

class OdcpiTimer : public LocTimer {
public:
    OdcpiTimer(GnssAdapter* adapter) :
            LocTimer("OdcpiTimer"), mAdapter(adapter), mActive(false) {}

    inline void start() {
        mActive = true;
        LocTimer::start(ODCPI_EXPECTED_INJECTION_TIME_MS);
    }
    inline void stop() {
        mActive = false;
        LocTimer::stop();
    }
    inline void restart() {
        stop();
        start();
    }
    inline bool isActive() {
        return mActive;
    }

private:
    // Override
    virtual void timeOutCallback() override;

    GnssAdapter* mAdapter;
    bool mActive;
};

// Timer to retry a keep-warm (M5/background) tracking session after a position failure.
// Started when reportPositionEvent delivers LOC_SESS_FAILURE while the current
// multiplexed session power-mode is GNSS_POWER_MODE_M5.
class KeepWarmSessionRetryTimer : public LocTimer {
public:
    KeepWarmSessionRetryTimer(GnssAdapter* adapter) :
            LocTimer("KeepWarmSessionRetryTimer"), mAdapter(adapter), mActive(false) {}

    inline void start() {
        mActive = true;
        LocTimer::start(KEEP_WARM_RETRY_TIMEOUT_MS);
    }
    inline void stop() {
        mActive = false;
        LocTimer::stop();
    }
    inline bool isActive() {
        return mActive;
    }

private:
    virtual void timeOutCallback() override;
    GnssAdapter* mAdapter;
    bool mActive;
};

class halResponseTimer : public LocTimer {

public:
    halResponseTimer(GnssAdapter* hal, LocationError err,
            uint32_t sessionID) :
            LocTimer("halResponseTimer"),
            mHal(hal),
            mErr(err),
            mSessionID(sessionID){}

    inline void startHalResponseTimer(LocationError errorStatus, uint32_t id, uint32_t timeout) {
        mErr = errorStatus;
        mSessionID = id;
        start(timeout);
    }
    void timeOutCallback() override;

private:
    GnssAdapter* mHal;
    LocationError mErr;
    uint32_t mSessionID;
};

struct MsgReportSPEPosition : public LocMsg {
    GnssAdapter& mAdapter;
    mutable UlpLocation mUlpLocation;
    mutable GpsLocationExtended mLocationExtended;
    mutable enum loc_sess_status mStatus;
    mutable LocPosTechMask mTechMask;

    inline MsgReportSPEPosition(GnssAdapter& adapter,
            const UlpLocation& ulpLocation,
            const GpsLocationExtended& locationExtended,
            enum loc_sess_status status,
            LocPosTechMask techMask) :
        LocMsg(),
        mAdapter(adapter),
        mUlpLocation(ulpLocation),
        mLocationExtended(locationExtended),
        mStatus(status),
        mTechMask(techMask) {}
    virtual void proc() const override;
};

class FuturePvtReportTimer : public LocTimer {
public:
    inline FuturePvtReportTimer(GnssAdapter& gnssAdapter, const MsgTask* msgTask) :
        LocTimer("FuturePvtTimer"),
        mAdapter(gnssAdapter),
        mMsgTask(msgTask),
        mUlpLocation{},
        mLocationExtended{},
        mStatus(LOC_SESS_FAILURE),
        mTechMask(0) {}

    inline void timeOutCallback() override {
        if (nullptr == mMsgTask) {
            return;
        }
        mMsgTask->sendMsg(new MsgReportSPEPosition(mAdapter, mUlpLocation,
                mLocationExtended, mStatus, mTechMask));
    }

    inline void saveLastPVT(const UlpLocation& ulpLocation,
            const GpsLocationExtended& locationExtended,
            enum loc_sess_status status,
            LocPosTechMask techMask) {
        mUlpLocation = ulpLocation;
        mLocationExtended = locationExtended;
        mStatus = status;
        mTechMask = techMask;
    }

private:
    GnssAdapter& mAdapter;
    const MsgTask* mMsgTask;
    mutable UlpLocation mUlpLocation;
    mutable GpsLocationExtended mLocationExtended;
    enum loc_sess_status mStatus;
    LocPosTechMask mTechMask;
};

enum PowerConnectState {
    POWER_CONNECT_UNKNOWN = -1,
    POWER_CONNECT_NO = 0,
    POWER_CONNECT_YES = 1,
};

typedef struct {
    bool isValid;
    bool enable;
    float tuncThresholdMs; // need to be specified if enable is true
    uint32_t energyBudget; // need to be specified if enable is true
} TuncConfigInfo;

typedef struct {
    bool isValid;
    bool enable;
} PaceConfigInfo;

typedef struct {
    bool isValid;
    bool enable;
    bool enableFor911;
} RobustLocationConfigInfo;

typedef struct {
    TuncConfigInfo tuncConfigInfo;
    PaceConfigInfo paceConfigInfo;
    RobustLocationConfigInfo robustLocationConfigInfo;
    LeverArmConfigInfo  leverArmConfigInfo;
} LocIntegrationConfigInfo;

typedef struct {
    bool isValid;
    GnssSvTypeConfig gnssSvTypeConfig;
} GnssConstellationConfig;

using namespace loc_core;

namespace loc_core {
    class SystemStatus;
}

typedef std::function<void(
    uint64_t gnssEnergyConsumedFromFirstBoot
)> GnssEnergyConsumedCallback;

struct CdfwInterface {
    void (*startDgnssApiService)(const MsgTask& msgTask,
            QDgnssModem3GppAvailCb modem3GppAvailCb);
    QDgnssListenerHDL (*createUsableReporter)(
            QDgnssSessionActiveCb sessionActiveCb);
    void (*destroyUsableReporter)(QDgnssListenerHDL handle);
    void (*reportUsable)(QDgnssListenerHDL handle, bool usable);
    void (*updateTrackingStatus)(bool trackingActive);
};

typedef uint16_t  DGnssStateBitMask;
#define DGNSS_STATE_ENABLE_NTRIP_COMMAND      0X01
#define DGNSS_STATE_NO_NMEA_PENDING           0X02
#define DGNSS_STATE_NTRIP_SESSION_STARTED     0X04

class GnssAdapter : public LocAdapterBase {
    friend MsgReportSPEPosition;
    LocGlinkBase* mLocGlinkProxy;
    int mLoadLocSlatePUNCModel;
    /* ==== Engine Hub ===================================================================== */
    EngineHubProxyBase* mEngHubProxy;
    bool mNHzNeeded;
    bool mSPEAlreadyRunningAtHighestInterval;

    /* ==== TRACKING ======================================================================= */
    // This variable will only be set to true if QMI Loc API call for
    // time based tracking session returns SUCCESS
    bool mTimeBasedTrackingRunning;
    TrackingOptionsMap mTimeBasedTrackingSessions;
    LocPosMode mLocPositionMode;
    PreciseType mPreciseType;
    CorrectionType mCorrectionType;
    // Boolean flag passed last time to setTribandState.
    bool mLastTribandState = false;
    // new members for SV/PVT pairing
    bool mSpePvtRegistered;
    bool mSpeSvRegistered;
    bool mAndroidReportSpeOnly;
    bool mReportSpeOnly;
    struct CachedSvData {
        bool isValid;
        GnssSvNotification svNotify;
    };
    struct CachedPvtData {
        bool isValid;
        loc_sess_status status;
        uint64_t apBootTimestamp;    // in ns
        uint64_t elapsedRealTime;    // in ns
        uint64_t elapsedRealTimeUnc; // in ns
        GnssLocationSvUsedInPosition gnssSvIdUsedInPosition;
        bool gnssSvIdUsedInPosAvail;
        GnssSvMbUsedInPosition gnssMbSvIdUsedInPosition;
        bool gnssMbSvIdUsedInPosAvail;
    };
    CachedSvData *mCachedSvNotify;
    CachedPvtData mCachedPvtData;
    FuturePvtReportTimer* mFuturePvtReportTimer;

    /* ==== CONTROL ======================================================================== */
    LocationControlCallbacks mControlCallbacks;
    uint32_t mAfwControlId;
    LocReqEngineTypeMask mNmeaReqEngTypeMask;
    uint64_t mPrevNmeaRptTimeNsec;
    GnssSvIdConfig mGnssSvIdConfig;
    GnssSvTypeConfig mGnssSeconaryBandConfig;
    // Holds the original input of constellation enablement/disablement
    // from XTRA, SV config via Location SDK has been deprecated
    GnssConstellationConfig mGnssSvTypeConfigs[SV_TYPE_CONFIG_MAX_SOURCE];
    bool mSupportNfwControl;
    LocIntegrationConfigInfo mLocConfigInfo;

    /* ==== AGPS =========================================================================== */
    // This must be initialized via initAgps()
    AgpsManager mAgpsManager;
    GnssSuplMode mSuplMode;
    void initAgps(const AgpsCbInfo& cbInfo);

    /* ==== NFW =========================================================================== */
    unordered_map<string, uint32_t> mNfws;
    inline void initNfw(const NfwCbInfo& cbInfo) {
        mControlCallbacks.nfwStatusCb = cbInfo.visibilityControlCb;
        mControlCallbacks.isInEmergencyStatusCb = cbInfo.isInEmergencySession;
    }

    powerIndicationCb mPowerIndicationCb;
    bool mGnssPowerStatisticsInit;
    uint64_t mBootReferenceEnergy;

    /* ==== Measurement Corrections========================================================= */
    bool mIsMeasCorrInterfaceOpen;
    bool initMeasCorr(bool bSendCbWhenNotSupported);

    /* ==== DGNSS Data Usable Report======================================================== */
    QDgnssListenerHDL mQDgnssListenerHDL;
    const CdfwInterface* mCdfwInterface;
    bool mDGnssNeedReport;
    bool mDGnssDataUsage;
    QDgnss3GppSourceBitMask m3GppSourceMask;
    void reportDGnssDataUsable(bool dgnssDataUsage);
    void updateModme3GppSourceStatus(QDgnss3GppSourceBitMask modem3GppSourceMask);

    /* ==== QWES Feature Status ============================================================ */
    bool mRlFeatureQwesEnabled;

    /* ==== ODCPI ========================================================================== */
    bool mInEmergency;
    LocGpsLocation mInjectedWifiFix;
    bool mInjectedWifiFixUsed;
    typedef uint8_t OdcpiStateMask;
    OdcpiStateMask mOdcpiStateMask;
    typedef enum {
        ODCPI_REQ_ACTIVE = (1<<0),
        CIVIC_ADDRESS_REQ_ACTIVE = (1<<1)
    } OdcpiStateBits;

    OdcpiPrioritytype mCallbackPriority;
    OdcpiTimer mOdcpiTimer;
    OdcpiRequestInfo mOdcpiRequest;
    std::unordered_map<OdcpiPrioritytype, odcpiRequestCallback> mNonEsOdcpiReqCbMap;
    void odcpiTimerExpire();
    std::function<void(const Location&)> mAddressRequestCb;

    /* ==== DELETEAIDINGDATA =============================================================== */
    uint64_t mLastDeleteAidingDataTime;

    /* === SystemStatus ===================================================================== */
    SystemStatus* mSystemStatus;
    std::string mServerUrl;
    std::string mMoServerUrl;
    XtraSystemStatusObserver mXtraObserver;
    bool mMpXtraEnabled;
    LocationSystemInfo mLocSystemInfo;
    // original input of blacklisted SVs from Android framework
    // via: adb shell settings put global gnss_satellite_blocklist
    std::vector<GnssSvIdSource> mBlacklistedSvIds;
    PowerStateType mSystemPowerState;
    PowerConnectState mPowerConnectState;
    bool mInDebugDataSession;

    /* === Misc ===================================================================== */
    bool mPowerOn;
    bool mEngHubLoadSuccessful;
    RealtimeEstimator mPositionElapsedRealTimeCal;

    /* === NativeAgpsHandler ======================================================== */
    NativeAgpsHandler mNativeAgpsHandler;

    /* === Misc callback from QMI LOC API ============================================== */
    GnssEnergyConsumedCallback mGnssEnergyConsumedCb;

    /*==== CONVERSION ===================================================================*/
    static void convertLocation(Location& out, const UlpLocation& ulpLocation,
                                const GpsLocationExtended& locationExtended,
                                loc_sess_status status);
    static void convertLocationInfo(GnssLocationInfoNotification& out,
                                    const GpsLocationExtended& locationExtended,
                                    loc_sess_status status);
    static uint16_t getNumSvUsed(uint64_t svUsedIdsMask,
                                 int totalSvCntInThisConstellation);

    static bool isEphNetworkBased(const GnssEphCommon& commanEphRpt);
    static void convertGpsEphemeris(const GpsEphemerisResponse& ephRpt,
            GpsEphemerisResponse& halEph);
    static void convertGalEphemeris(const GalileoEphemerisResponse& ephRpt,
            GalileoEphemerisResponse& halEph);
    static void convertGloEphemeris(const GlonassEphemerisResponse& ephRpt,
            GlonassEphemerisResponse& halEph);
    static void convertBdsEphemeris(const BdsEphemerisResponse& ephRpt,
            BdsEphemerisResponse& halEph);
    static void convertQzssEphemeris(const QzssEphemerisResponse& ephRpt,
            QzssEphemerisResponse& halEph);
    static void convertNavicEphemeris(const NavicEphemerisResponse& ephRpt,
            NavicEphemerisResponse& halEph);
    static void convertEphReportInfo(const GnssSvEphemerisReport& svEphemeris,
            GnssSvEphemerisReport& ephInfo, bool& needToReportEph);

    /* ======== UTILITIES ================================================================== */
    inline void initOdcpi(const odcpiRequestCallback& callback,
                          OdcpiPrioritytype priority,
                          OdcpiCallbackTypeMask typeMask);
    inline void deRegisterOdcpi(OdcpiPrioritytype priority, OdcpiCallbackTypeMask typeMask) {
        if (typeMask & NON_EMERGENCY_ODCPI) {
            mNonEsOdcpiReqCbMap.erase(priority);
        }
    }
    inline void injectOdcpi(const Location& location);
    void fireOdcpiRequest(const OdcpiRequestInfo& request);
    inline void setAddressRequestCb(const std::function<void(const Location&)>& addressRequestCb)
    { mAddressRequestCb = addressRequestCb;}
    inline void injectLocationAndAddr(const Location& location, const GnssCivicAddress& addr)
    { mLocApi->injectPositionAndCivicAddress(location, addr);}
    void fillElapsedRealTime(const GpsLocationExtended& locationExtended,
                             GnssLocationInfoNotification& out);
    void fillElapsedRealTimeForMeas(GnssMeasurements& svMeasurementSet);
    void combineBlacklistSvs(const GnssSvIdConfig& blacklistSvs,
            const GnssSvTypeConfig& constellationConfig,
            GnssSvIdConfig& combinedBlacklistSvs);

    /*==== DGnss Ntrip Source ==========================================================*/
    StartDgnssNtripParams   mStartDgnssNtripParams;
    bool    mSendNmeaConsent;
    DGnssStateBitMask   mDgnssState;
    void checkUpdateDgnssNtrip(bool isLocationValid);
    void stopDgnssNtrip();
    uint64_t   mDgnssLastNmeaBootTimeMilli;

    /*==== Signal type capabilities ====================================================*/
    GnssCapabNotification mGnssCapabNotification;

    /*==== 3rd party NTN status ========================================================*/
    bool mIsNtnStatusValid;
    GnssSignalTypeMask mNtnSignalTypeConfigMask;

    /*==== Preferred Constellation =====================================================*/
    GnssSvType mPreferredConstellation;

    /*==== WakeLock acquire/release based on TBF ==================================*/
    uint32_t mWakeLockEnableTbfThreshold;
    void acquireWakeLockBasedOnTBF(uint32_t tbfInMs);

    /*==== Keep-warm session retry timer ==========================================*/
    KeepWarmSessionRetryTimer* mKeepWarmRetryTimer;
    bool isCurrentSessionKeepWarm();

protected:

    /* ==== CLIENT ========================================================================= */
    virtual void updateClientsEventMask();
    virtual void stopClientSessions(LocationAPI* client, bool eraseSession = true);
    inline void setNmeaReportRateConfig();
    halResponseTimer mResponseTimer;
    inline bool isAssistedGpsEnabled() { return mNativeAgpsHandler.isAssistedGpsEnabled(); }

public:
    GnssAdapter();
    virtual inline ~GnssAdapter() {
    }

    /* ==== SSR ============================================================================ */
    /* ======== EVENTS ====(Called from QMI Thread)========================================= */
    virtual void handleEngineUpEvent();
    /* ======== UTILITIES ================================================================== */
    void restartSessions(bool modemSSR = false);
    void checkAndRestartSPESession();
    void suspendSessions();

    /* ==== CLIENT ========================================================================= */
    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    virtual void addClientCommand(LocationAPI* client, const LocationCallbacks& callbacks);

    /* ==== TRACKING ======================================================================= */
    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    uint32_t startTrackingCommand(
            LocationAPI* client, const TrackingOptions& trackingOptions);
    void updateTrackingOptionsCommand(
            LocationAPI* client, uint32_t id, const TrackingOptions& trackingOptions);
    void stopTrackingCommand(LocationAPI* client, uint32_t id);
    /* ======== RESPONSES ================================================================== */
    void reportResponse(LocationAPI* client, LocationError err, uint32_t sessionId);
    /* ======== UTILITIES ================================================================== */
    bool isValidTrackingSession(LocationAPI* client, uint32_t sessionId);
    bool hasCallbacksToStartTracking(LocationAPI* client);
    void saveTrackingSession(LocationAPI* client, uint32_t sessionId,
                             const TrackingOptions& trackingOptions);
    void eraseTrackingSession(LocationAPI* client, uint32_t sessionId);

    bool setLocPositionMode(const LocPosMode& mode);
    LocPosMode& getLocPositionMode() { return mLocPositionMode; }

    void reStartTimeBasedTracking();

    bool startTimeBasedTrackingMultiplex(LocationAPI* client, uint32_t sessionId,
                                         const TrackingOptions& trackingOptions);
    void startTimeBasedTracking(LocationAPI* client, uint32_t sessionId,
            const TrackingOptions& trackingOptions);
    bool stopTimeBasedTrackingMultiplex(LocationAPI* client, uint32_t id);
    void stopTracking(LocationAPI* client = nullptr, uint32_t id = 0);
    bool updateTrackingMultiplex(LocationAPI* client, uint32_t id,
            const TrackingOptions& trackingOptions);
    void updateTracking(LocationAPI* client, uint32_t sessionId,
            const TrackingOptions& updatedOptions, const TrackingOptions& oldOptions);
    bool checkAndSetSPEToRunforNHz(TrackingOptions & out);
    void getNavMsgAuthStatus(GnssSvType svType, uint32_t sessionId);
    uint32_t getNavMsgAuthStatusCommand(GnssSvType svType);

#ifdef USE_GLIB
    void setConstrainedTunc(bool enable, float tuncConstraint,
                            uint32_t energyBudget, uint32_t sessionId);
    void setPositionAssistedClockEstimator(bool enable, uint32_t sessionId);
    void gnssUpdateSvConfig(uint32_t sessionId,
                        const GnssSvTypeConfig& constellationEnablementConfig,
                        const GnssSvIdConfig& blacklistSvConfig);

    void gnssUpdateSecondaryBandConfig(
        uint32_t sessionId, const GnssSvTypeConfig& secondaryBandConfig);
    void gnssGetSecondaryBandConfig(uint32_t sessionId);
#endif
    void resetSvConfig(uint32_t sessionId);
#ifdef USE_GLIB
    void configLeverArm(uint32_t sessionId, const LeverArmConfigInfo& configInfo);
#endif
    void initRobustLocationConfig(); // Initial RL Config
    void configRobustLocation(bool enable, bool enableForE911,
            LocApiResponse* locApiResponse = nullptr); // Command based config
    void configRobustLocation(
            LocApiResponse* locApiResponse = nullptr); // Session based config
#ifdef USE_GLIB
    void configMinGpsWeek(uint32_t sessionId, uint16_t minGpsWeek);
#endif
    void injectMmfData(uint32_t sessionId, const GnssMapMatchedData& mapData);

    /* ==== CONTROL CLIENT ================================================================= */
    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    uint32_t enableCommand(LocationTechnologyType techType);
    void disableCommand(uint32_t id);
    void setControlCallbacksCommand(LocationControlCallbacks& controlCallbacks);
    void readConfigCommand();
    void requestUlpCommand();
    void initEngineHubCommand();
    void initLocGlinkCommand();
    uint32_t* gnssUpdateConfigCommand(const GnssConfig& config);
    uint32_t* gnssGetConfigCommand(GnssConfigFlagsMask mask);
    uint32_t gnssDeleteAidingDataCommand(const GnssAidingData& data);
    void deleteAidingData(const GnssAidingData &data, uint32_t sessionId);
#ifdef _ANDROID_
    void gnssUpdateXtraThrottleCommand(const bool enabled);
#endif
    std::vector<LocationError> gnssUpdateConfig(const std::string& oldMoServerUrl,
            const std::string& moServerUrl,
            const std::string& serverUrl,
            GnssConfig& gnssConfigRequested,
            GnssConfig& gnssConfigNeedEngineUpdate, size_t count = 0);

    /* ==== GNSS SV TYPE CONFIG ============================================================ */
    /* ==== COMMANDS ====(Called from Client Thread)======================================== */
    /* ==== These commands are received directly from client bypassing Location API ======== */
    void gnssUpdateSvTypeConfigCommand(const GnssSvTypeConfig& config,
            GnssSvTypeConfigSource source);

    /* ==== UTILITIES ====================================================================== */
    LocationError gnssSvIdConfigUpdateSync(const std::vector<GnssSvIdSource>& blacklistedSvIds);
    LocationError gnssSvConfigUpdate();
    bool gnssSetSvTypeConfig(const GnssSvTypeConfig& config, GnssSvTypeConfigSource source);
    GnssSvTypeConfig gnssCombineSvTypeConfigs();
    void setConfig();
    void setSuplMode();
    void gnssSecondaryBandConfigUpdate(LocApiResponse* locApiResponse= nullptr);
#ifdef _ANDROID_
    uint32_t getNfwControlBits(const std::vector<std::string>& enabledNfws);
#endif
    void readNfwLockConfig();

    /* ========= AGPS ====================================================================== */
    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    void initDefaultAgpsCommand();
    void initAgpsCommand(const AgpsCbInfo& cbInfo);
#ifdef _ANDROID_
    void initNfwCommand(const NfwCbInfo& cbInfo);
#endif
    void dataConnOpenCommand(AGpsExtType agpsType,
            const char* apnName, int apnLen, AGpsBearerType bearerType);
    void dataConnClosedCommand(AGpsExtType agpsType);
    void dataConnFailedCommand(AGpsExtType agpsType);
    void getGnssEnergyConsumedCommand(GnssEnergyConsumedCallback energyConsumedCb);
#ifdef _ANDROID_
    void nfwControlCommand(const std::vector<std::string>& enabledNfws);
#endif
#ifdef USE_GLIB
    uint32_t setConstrainedTuncCommand (bool enable, float tuncConstraint,
                                        uint32_t energyBudget);
    uint32_t setPositionAssistedClockEstimatorCommand (bool enable);
    uint32_t gnssUpdateSvConfigCommand(const GnssSvTypeConfig& constellationEnablementConfig,
                                       const GnssSvIdConfig& blacklistSvConfig);
    uint32_t gnssUpdateSecondaryBandConfigCommand(
                                       const GnssSvTypeConfig& secondaryBandConfig);
    uint32_t gnssGetSecondaryBandConfigCommand();
    uint32_t configLeverArmCommand(const LeverArmConfigInfo& configInfo);
#endif
    uint32_t configRobustLocationCommand(bool enable, bool enableForE911);
#ifdef _ANDROID_
    bool openMeasCorrCommand(const measCorrSetCapabilitiesCallback setCapabilitiesCb);
    bool measCorrSetCorrectionsCommand(const GnssMeasurementCorrections& gnssMeasCorr);
#endif
    inline void closeMeasCorrCommand() { mIsMeasCorrInterfaceOpen = false; }
#ifdef _ANDROID_
    uint32_t getAntennaeInfoCommand(AntennaInfoCallback* antennaInfoCallback);
#endif
#ifdef USE_GLIB
    uint32_t configMinGpsWeekCommand(uint16_t minGpsWeek);
    uint32_t configDeadReckoningEngineParamsCommand(const DeadReckoningEngineConfig& dreConfig);
    uint32_t configEngineRunStateCommand(PositioningEngineMask engType,
                                         LocEngineRunState engState);
    uint32_t configOutputNmeaTypesCommand(GnssNmeaTypesMask enabledNmeaTypes,
                                          GnssGeodeticDatumType nmeaDatumType,
                                          LocReqEngineTypeMask nmeaReqEngTypeMask);
#endif
    inline void setNmeaReqEngTypeMask (LocReqEngineTypeMask nmeaReqEngTypeMask) {
        mNmeaReqEngTypeMask = nmeaReqEngTypeMask;
    }
#ifdef _ANDROID_
    void powerIndicationInitCommand(const powerIndicationCb powerIndicationCallback);
    void powerIndicationRequestCommand();
#endif
#ifdef USE_GLIB
    uint32_t configEngineIntegrityRiskCommand(PositioningEngineMask engType,
                                              uint32_t integrityRisk);
    uint32_t configXtraParamsCommand(bool enable, const XtraConfigParams& xtraParams);
#endif
    uint32_t getXtraStatusCommand();
    uint32_t registerXtraStatusUpdateCommand(bool registerUpdate);
    void setPreciseSessionConfig(PreciseType preciseType);
    uint32_t configMerkleTreeCommand(const char * merkleTreeConfigBuffer, int bufferLength);
    uint32_t configOsnmaEnablementCommand(bool enable);
#ifdef USE_GLIB
    uint32_t gnssInjectMmfDataCommand(const GnssMapMatchedData& data);
#endif
    uint32_t gnssInjectXtraUserConsentCommand(const bool xtraUserConsent);
#ifdef _ANDROID_
    void set3rdPartyNtnCapabilityCommand(bool isCapable);
    void getNtnConfigSignalMaskCommand();
    void setNtnConfigSignalMaskCommand(GnssSignalTypeMask gpsSignalTypeConfigMask);
    void injectSuplCertCommand(int32_t suplCertId, const std::vector<uint8_t>& suplCertData);
    void setPreferredConstellationCommand(GnssSvType type);
#endif

    /* ========= ODCPI ===================================================================== */
    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    void initOdcpiCommand(const odcpiRequestCallback& callback,
                          OdcpiPrioritytype priority,
                          OdcpiCallbackTypeMask typeMask);
    void deRegisterOdcpiCommand(OdcpiPrioritytype priority, OdcpiCallbackTypeMask typeMask);
    void injectOdcpiCommand(const Location& location);
#ifdef _ANDROID_
    void setAddressRequestCbCommand(const std::function<void(const Location&)>& addressRequestCb);
    void injectLocationAndAddrCommand(const Location& location, const GnssCivicAddress& addr);
#endif
    /* ======== RESPONSES ================================================================== */
    void reportResponse(LocationError err, uint32_t sessionId);
    void reportResponse(size_t count, LocationError* errs, uint32_t* ids);
    /* ======== UTILITIES ================================================================== */
    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    void setAfwControlId(uint32_t id) { mAfwControlId = id; }
    uint32_t getAfwControlId() { return mAfwControlId; }
    virtual bool isInSession() { return !mTimeBasedTrackingSessions.empty(); }
    bool isPreciseSession() { return isInSession() && (mPreciseType != PRECISE_TYPE_UNKNOWN); }
    uint32_t getFgTrackingSessionCount();
    void initDefaultAgps();
    bool initEngineHub();
    inline bool isPreciseEnabled() {
        return (mPpFeatureStatusMask &
                  (DLP_FEATURE_ENABLED_BY_DEFAULT | WOCS_FEATURE_ENABLED_BY_DEFAULT));
    }
    inline bool isQppeEnabled() {
        return (ContextBase::mIzat_process_conf.engineServiceInfo.ppeIntEnabled &&
                isPreciseEnabled());
    }
    inline bool isQfeEnabled() {
        return (ContextBase::mIzat_process_conf.engineServiceInfo.dreIntEnabled &&
                isPreciseEnabled());
    }
    inline bool isMlpEnabled() {
        return mPpFeatureStatusMask & (MLP_FEATURE_ENABLED_BY_DEFAULT);
    }
    inline bool isNtripSourceNeeded () {
        return (mPreciseType == PRECISE_TYPE_EDGNSS || mPreciseType == PRECISE_TYPE_RTK) &&
                (mCorrectionType != CORRECTION_TYPE_3GPP);
    }
    bool isStandAloneCDParserPELib();
    bool isEngineServiceEnable();
    bool initLocGlinkProxy();
    void initCDFWService();
    inline void halResponseTimerStart(LocationError err, uint32_t id, uint32_t timeout) {
        mResponseTimer.startHalResponseTimer(err, id, timeout);
    }

    void odcpiTimerExpireEvent();
    void keepWarmRetryTimerExpireEvent();

    /* ==== REPORTS ======================================================================== */
    virtual void handleEngineLockStatusEvent(EngineLockState engineLockState);
    void handleEngineLockStatus(EngineLockState engineLockState);
    /* ======== EVENTS ====(Called from QMI/EngineHub Thread)================================== */
    virtual void reportPositionEvent(const UlpLocation& ulpLocation,
                                     const GpsLocationExtended& locationExtended,
                                     enum loc_sess_status status,
                                     LocPosTechMask techMask);
    void reportEnginePositionsEvent(unsigned int count,
                                    EngineLocationInfo* locationArr);
    virtual void reportPropogatedPuncEvent(LocGpsLocation gpsLocation);

    virtual void reportSvEvent(const GnssSvNotification& svNotify);
    virtual void reportDataEvent(const GnssDataNotification& dataNotify);
    virtual void reportGnssMeasurementsEvent(const GnssMeasurements& gnssMeasurements);
    virtual void reportSvPolynomialEvent(GnssSvPolynomial &svPolynomial);
    virtual void reportSvEphemerisEvent(GnssSvEphemerisReport & svEphemeris);
    virtual void reportGnssSvIdConfigEvent(const GnssSvIdConfig& config);
    virtual void reportGnssConfigEvent(uint32_t sessionId, const GnssConfig& gnssConfig);
    virtual bool reportGnssEngEnergyConsumedEvent(uint64_t energyConsumedSinceFirstBoot);
    virtual void reportLocationSystemInfoEvent(const LocationSystemInfo& locationSystemInfo);
    virtual void reportDcMessage(const GnssDcReportInfo& dcReport);
    virtual void reportSignalTypeCapabilities(const GnssCapabNotification& gnssCapabNotification);
    virtual bool requestATL(int connHandle, LocAGpsType agps_type,
                            LocApnTypeMask apn_type_mask, LocSubId sub_id, uint32_t timeout);
    virtual bool releaseATL(int connHandle, uint32_t timeout);
    virtual bool requestOdcpiEvent(OdcpiRequestInfo& request);
    virtual bool reportDeleteAidingDataEvent(GnssAidingData& aidingData);
    virtual bool reportKlobucharIonoModelEvent(GnssKlobucharIonoModel& ionoModel);
    virtual bool reportGnssAdditionalSystemInfoEvent(
            GnssAdditionalSystemInfo& additionalSystemInfo);
    virtual void reportNfwNotificationEvent(GnssNfwNotification& notification);
    virtual void reportEngDebugDataInfoEvent(GnssEngineDebugDataInfo&
            gnssEngineDebugDataInfo) override;
    virtual bool reportQwesCapabilities
    (
        const std::unordered_map<LocationQwesFeatureType, bool> &featureMap
    );
    void reportPdnTypeFromWds(int pdnType, AGpsExtType agpsType, std::string apnName,
            AGpsBearerType bearerType);
    void reportXtraMpDisabledEvent();
    void reportNtnStatusEvent(LocationError status,
            const GnssSignalTypeMask& gpsSignalTypeConfigMask, bool isSetResponse);
    void reportNtnConfigUpdateEvent(const GnssSignalTypeMask& gpsSignalTypeConfigMask);

    /* ======== UTILITIES ================================================================= */
    bool needReportForClient(LocationAPI* client, enum loc_sess_status status);
    inline bool needReportForAnyClient(enum loc_sess_status status) {
        return needReportForClient(nullptr, status);
    }
    void updateAndReportSv(GnssSvNotification& svNotify);
    void processPvtSvReportPairing(const UlpLocation& ulpLocation,
            const GpsLocationExtended& locationExtended, enum loc_sess_status sessionStatus);
    void saveGnssSvIdUsedInfo(const GpsLocationExtended& locationExtended);
    bool isFusedFix(const GpsLocationExtended& locationExtended) {
        return (locationExtended.flags & GPS_LOCATION_EXTENDED_HAS_OUTPUT_ENG_TYPE) &&
                (LOC_OUTPUT_ENGINE_FUSED == locationExtended.locOutputEngType);
    }
    void populateNlpPosition(Location& location, double latitude, double longitude, float accuracy);
    /** Y2038- Compliant */
    bool needToGenerateNmeaReport(const uint32_t &gpsTimeOfWeekMs,
            const struct timespec64_t &apTimeStamp);
    bool needReportEnginePosition();
    void notifyPreciseLocation();

    void reportPosition(const UlpLocation &ulpLocation,
                        const GpsLocationExtended &locationExtended,
                        enum loc_sess_status status,
                        LocPosTechMask techMask);
    void reportPositionNmea(const UlpLocation& ulpLocation,
                            const GpsLocationExtended& locationExtended,
                            enum loc_sess_status status,
                            LocPosTechMask techMask);
    void reportNmeaArray(std::vector<std::string>& nmeaArrayStr,
                         LocOutputEngineType engineType,
                         bool isSvNmea);
    bool reportEnginePositions(unsigned int count,
                               const EngineLocationInfo* locationArr);
    bool reportSpeAsEnginePosition(const UlpLocation& ulpLocation,
                                   const GpsLocationExtended& locationExtended,
                                   enum loc_sess_status status);
    void reportSv(GnssSvNotification& svNotify);
    void reportNmea(const char* nmea, size_t length,
                    LocOutputEngineType engineType = LOC_OUTPUT_ENGINE_FUSED,
                    bool isSvNmea = false);
    void reportData(GnssDataNotification& dataNotify);
    void reportGnssMeasurementData(const GnssMeasurementsNotification& measurements);
    void reportGnssSvIdConfig(const GnssSvIdConfig& config);
    void requestOdcpi(const OdcpiRequestInfo& request);
    void invokeGnssEnergyConsumedCallback(uint64_t energyConsumedSinceFirstBoot);
    void saveGnssEnergyConsumedCallback(GnssEnergyConsumedCallback energyConsumedCb);
    void reportLocationSystemInfo(const LocationSystemInfo & locationSystemInfo);
    inline void reportNfwNotification(const GnssNfwNotification& notification) {
        if (NULL != mControlCallbacks.nfwStatusCb) {
            mControlCallbacks.nfwStatusCb(notification);
        }
    }
    void reportSvEphemerisData (const GnssSvEphemerisReport& svEphemeris);
    void updateSystemPowerState(PowerStateType systemPowerState);
    void reportSvPolynomial(const GnssSvPolynomial &svPolynomial);

#ifdef _ANDROID_
    std::vector<double> parseDoublesString(char* dString);
    void reportGnssAntennaInformation(AntennaInfoCallback* cb);
#endif
    inline void setPowerIndicationCb(const powerIndicationCb powerIndicationCallback) {
        mPowerIndicationCb = powerIndicationCallback;
    }
    void initGnssPowerStatistics();
    /*======== GNSSDEBUG ================================================================*/
#ifdef _ANDROID_
    bool getDebugReport(GnssDebugReport& report);
#endif
    /* get AGC information from system status and fill it */
    void getAgcInformation(GnssMeasurementsNotification& measurements, int msInWeek);
    /* get Data information from system status and fill it */
    void getDataInformation(GnssDataNotification& data, int msInWeek);
    void reportEngDebugDataInfo(const GnssEngineDebugDataInfo& gnssEngineDebugDataInfo);
    /*==== SYSTEM STATUS ================================================================*/
    inline SystemStatus* getSystemStatus(void) { return mSystemStatus; }
    std::string& getServerUrl(void) { return mServerUrl; }
    std::string& getMoServerUrl(void) { return mMoServerUrl; }

    /*==== CONVERSION ===================================================================*/
    static uint32_t convertSuplVersion(const GnssConfigSuplVersion suplVersion);
    static uint32_t convertEP4ES(const GnssConfigEmergencyPdnForEmergencySupl);
    static uint32_t convertLppeCp(const GnssConfigLppeControlPlaneMask lppeControlPlaneMask);
    static uint32_t convertLppeUp(const GnssConfigLppeUserPlaneMask lppeUserPlaneMask);
    static uint32_t convertAGloProt(const GnssConfigAGlonassPositionProtocolMask);
    static uint32_t convertSuplMode(const GnssConfigSuplModeMask suplModeMask);
#ifdef _ANDROID_
    static void convertSatelliteInfo(std::vector<GnssDebugSatelliteInfo>& out,
                                     const GnssSvType& in_constellation,
                                     const SystemStatusReports& in);
#endif
    static bool convertToGnssSvIdConfig(
            const std::vector<GnssSvIdSource>& blacklistedSvIds, GnssSvIdConfig& config);
    static void convertFromGnssSvIdConfig(
            const GnssSvIdConfig& svConfig, std::vector<GnssSvIdSource>& blacklistedSvIds);
    static void convertGnssSvIdMaskToList(
            uint64_t svIdMask, std::vector<GnssSvIdSource>& svIds,
            GnssSvId initialSvId, GnssSvType svType);
    static void computeVRPBasedLla(const UlpLocation& loc, GpsLocationExtended& locExt,
                                   const LeverArmConfigInfo& leverArmConfigInfo);

    void injectLocationCommand(double latitude, double longitude, float accuracy);

    void injectTimeCommand(int64_t time, int64_t timeReference, int32_t uncertainty);

    /* ==== MISCELLANEOUS ================================================================== */
    /* ======== UTILITIES ================================================================== */
    inline PowerStateType getSystemPowerState() { return mSystemPowerState; }

    void setSuplHostServer(const char* server, int port, LocServerType type);

    /* ======== COMMANDS ====(Called from Client Thread)==================================== */
    void updateSystemPowerStateCommand(PowerStateType systemPowerState);
#ifdef _ANDROID_
    void updatePowerConnectStateCommand(bool connected);
#endif
    void setTribandState();
    /*==== DGnss Usable Report Flag ====================================================*/
    inline void setDGnssUsableFLag(bool dGnssNeedReport) { mDGnssNeedReport = dGnssNeedReport;}
    inline bool isNMEAPrintEnabled() {
       return ((mContext != NULL) && (0 != mContext->mGps_conf.ENABLE_NMEA_PRINT));
    }

    /*==== DGnss Ntrip Source ==========================================================*/
#ifdef _ANDROID_
    void updateNTRIPGGAConsentCommand(bool consentAccepted) { mSendNmeaConsent = consentAccepted; }
    void enablePPENtripStreamCommand(const GnssNtripConnectionParams& params, bool enableRTKEngine);
    void disablePPENtripStreamCommand();
    void handleEnablePPENtrip(const GnssNtripConnectionParams& params, bool enableRTKEngine);
    void handleDisablePPENtrip();
    binder_status_t dump(int fd, const char** args, uint32_t numArgs);
#endif
    inline bool isDgnssNmeaRequired() { return mSendNmeaConsent &&
            mStartDgnssNtripParams.ntripParams.requiresNmeaLocation;}
    void readPPENtripConfig();

    void handleFeatureStatusUpdateFromEHub(
            const std::unordered_map<LocationQwesFeatureType, bool> &featureMap);
#ifdef USE_GLIB
    void restoreConfigFromNvm();
    LeverArmConfigInfo readVrpDataFromNvm();
    bool storeVrpData2Nvm(const LeverArmConfigInfo& configInfo);
#endif

    // Debug Report init/deinit calls from LocAidl
    void setDebugSessionStatusCommand(bool debugSessionStatus);
};

#endif //GNSS_ADAPTER_H
