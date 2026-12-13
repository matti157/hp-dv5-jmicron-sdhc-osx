#include "License.h"
/*****************************************************************************/
/* Build Configuration Defines */

/* Debug - mostly turns on more logging */
//#define __DEBUG__	1

/*
 * Builds the driver to prohibit writes to the card.  Useful while building
 * confidence in changes without corrupting data.
 */
#ifndef DV5_WRITABLE
#define READONLY_DRIVER 1
#endif

/*
 * Builds the driver with High Speed Card support.
 */
//#define HIGHSPEED_CARD_MODE	1

/*
 * Builds the driver with 4-bit Bus support.
 */
#define WIDE_BUS_MODE	1

/*
 * Use multiblock reads/writes.  Define to either 0 or 1
 */
#define USE_MULTIBLOCK	1

/*
 * Use SDMA reads/writes.  Define to either 0 or 1
 */
#define USE_SDMA 1

/*
 * The Linux driver for this device claimed that the card needs to be reset
 * after every command.  That doesn't seem to be necessary so we turn on
 * NO_RESET_WAR.
 */
#define NO_RESET_WAR	1

#define SDMA_BUFFER_SIZE 32768
#define SDMA_BUFFER_SIZE_IN_REG 0x3000 /* see def. of Block Size Register */
#define SDMA_RETRY_COUNT 5


/*****************************************************************************/
//#include <libkern/OSByteOrder.h>

#include "VoodooSDHC.h"
#include "SDHCI_Register_Map.h"
#include "SD_Commands.h"
#include "sdhci.h"

#define MAX(a, b)	((a) > (b) ? (a) : (b))
#define MIN(a, b)	((a) < (b) ? (a) : (b))

#define	super IOBlockStorageDevice

OSDefineMetaClassAndStructors ( VoodooSDHC, IOBlockStorageDevice );

/*****************************************************************************/
/* Helper Functions */
/*
 * read_block_pio:  Read a single 512 byte  block of data with no error
 *		    checking from a PIO address to memory.
 *	volatile UInt32 *reg_addr:  Address of card's PIO register
 *	UInt8 *buf:  Buffer in which to place data - m
 */
static inline void read_block_pio(volatile UInt32 *reg_addr, UInt32 *buf) {
	UInt32 *bufp = buf;

	for (int i = 0; i < 512 / sizeof(UInt32); i++) {
		*bufp++ =  *reg_addr;
	}
}

/*****************************************************************************/
/* Main Driver Code */

/*
 * init:  Initialize driver.  Returns true on success, false on failure
 *	OSDictionary *properties:  Driver properties passed in
 */
bool VoodooSDHC::init(OSDictionary *properties)
{
	pciDevice = NULL;
	PCIRegMap = NULL;
	pciConfigured = false;
	locksReady = false;
	workLoop = NULL;
	sdmaBuffDesc = NULL;
	sdmaCond = NULL;
	mediaStateLock = NULL;
	interruptSrc = NULL;
	timerSrc = NULL;
	bzero(PCIRegP, sizeof(PCIRegP));
	bzero(SDCIDReg, sizeof(SDCIDReg));
	cardPresence = kCardNotPresent;
	if (!super::init(properties))
		return false;
	workLoop = IOWorkLoop::workLoop();
	return workLoop != NULL;
}

void VoodooSDHC::free()
{
	restorePCI();
	if (PCIRegMap) {
		PCIRegMap->release();
		PCIRegMap = NULL;
	}
	if (sdmaBuffDesc) {
		sdmaBuffDesc->release();
		sdmaBuffDesc = NULL;
	}
	if (sdmaCond) IOLockFree(sdmaCond);
	if (mediaStateLock) IOLockFree(mediaStateLock);
	if (locksReady) lock.free();
	if (workLoop) workLoop->release();
	super::free();
}

/*
 * start:  Starts driver.  Called upon insertion of card.  Returns true
 *	   on success, false on failure.
 *		IOService *provider:  Provider structure
 */
bool VoodooSDHC::start(IOService *provider)
{
	pciDevice = OSDynamicCast(IOPCIDevice, provider);
	if (!pciDevice || pciDevice->configRead16(0) != 0x197b ||
		pciDevice->configRead16(2) != 0x2382 || !super::start(provider))
		return false;
	if (!lock.init()) return false;
	locksReady = true;
	sdmaCond = IOLockAlloc();
	mediaStateLock = IOLockAlloc();
	if (!sdmaCond || !mediaStateLock) return false;

	// JMB38x SDMA uses 32-bit addresses, including on a 64-bit kernel.
	sdmaBuffDesc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
		kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous,
		SDMA_BUFFER_SIZE * 2, 0xffffffffULL);
	if (!sdmaBuffDesc) return false;
	addr64_t physical = sdmaBuffDesc->getPhysicalSegment(0, NULL);
	UInt32 alignment = (SDMA_BUFFER_SIZE - physical % SDMA_BUFFER_SIZE) % SDMA_BUFFER_SIZE;
	if (!physical || physical + alignment + SDMA_BUFFER_SIZE > 0x100000000ULL)
		return false;
	physSdmaBuff = physical + alignment;
	virtSdmaBuff = (char *)sdmaBuffDesc->getBytesNoCopy() + alignment;

	originalPMOS = pciDevice->configRead8(0xae);
	originalCommand = pciDevice->configRead16(4);
	pciDevice->setMemoryEnable(true);
	pciDevice->setBusMasterEnable(true);
	pciDevice->configWrite8(0xae, originalPMOS | 0x47);
	pciConfigured = true;
	if (!setup(provider)) {
		restorePCI();
		return false;
	}

	timerSrc = IOTimerEventSource::timerEventSource(this, timerHandler);
	if (!timerSrc || workLoop->addEventSource(timerSrc) != kIOReturnSuccess) {
		restorePCI();
		if (timerSrc) { timerSrc->release(); timerSrc = NULL; }
		return false;
	}
#ifdef READONLY_DRIVER
	setProperty("DV5ReadOnly", true);
#else
	setProperty("DV5ReadOnly", false);
#endif
	setProperty("DV5TransferMode", "SDMA bounded polling");
	IOLog("DV5SDHC: started 197b:2382, present=%08x caps=%08x version=%04x pmos=%02x mmc=%02x\n",
		PCIRegP[0]->PresentState, PCIRegP[0]->Capabilities[0], PCIRegP[0]->HostControllerVer,
		pciDevice->configRead8(0xae), *(volatile UInt8 *)((char *)PCIRegP[0] + 0xc0));
	registerService();
	timerSrc->setTimeoutMS(50);
	return true;
}

/*
 * setup:  Initializes I/O, called upon start and resume, returns true on success.
 *		IOService *provider:  Provider structure
 */
bool VoodooSDHC::setup(IOService *provider)
{
	if (!PCIRegMap) {
		PCIRegMap = provider->mapDeviceMemoryWithIndex(0);
		if (!PCIRegMap || PCIRegMap->getLength() < sizeof(SDHCIRegMap_t))
			return false;
		PCIRegP[0] = (SDHCIRegMap_t *)PCIRegMap->getVirtualAddress();
		originalMMC = *(volatile UInt8 *)((char *)PCIRegP[0] + 0xc0);
	}
	PCIRegP[0]->NormalIntSignalEn = 0;
	PCIRegP[0]->ErrorIntSignalEn = 0;
	PCIRegP[0]->PowerControl = 0;
	if (!Reset(0, FULL_RESET)) return false;
	*(volatile UInt8 *)((char *)PCIRegP[0] + 0xc0) = originalMMC | 1;
	PCIRegP[0]->NormalIntStatusEn = 0xffff;
	PCIRegP[0]->ErrorIntStatusEn = 0xffff;
	IOSleep(10);
	return true;
}

/*
 * stop:  Called on completion of service, such as ejection of card's
 *	  filesystem.
 *	IOService *provider:  Our provider structure
 */
void VoodooSDHC::restorePCI()
{
	if (!pciConfigured) return;
	if (PCIRegP[0]) {
		PCIRegP[0]->NormalIntSignalEn = 0;
		PCIRegP[0]->ErrorIntSignalEn = 0;
		PCIRegP[0]->PowerControl = 0;
		*(volatile UInt8 *)((char *)PCIRegP[0] + 0xc0) = originalMMC;
	}
	pciDevice->configWrite8(0xae, originalPMOS);
	pciDevice->configWrite16(4, (pciDevice->configRead16(4) & ~6) | (originalCommand & 6));
	pciConfigured = false;
}

IOReturn VoodooSDHC::stopAction(OSObject *owner, void *, void *, void *, void *)
{
	VoodooSDHC *self = static_cast<VoodooSDHC *>(owner);
	self->lock.lock();
	if (self->timerSrc) {
		self->timerSrc->cancelTimeout();
		self->timerSrc->disable();
		self->workLoop->removeEventSource(self->timerSrc);
		self->timerSrc->release();
		self->timerSrc = NULL;
	}
	self->restorePCI();
	self->lock.unlock();
	return kIOReturnSuccess;
}

void VoodooSDHC::stop(IOService *provider)
{
	workLoop->runAction(stopAction, this);
	super::stop(provider);
}
/*
 * dumpRegs:  Dump selected Host registers.  Only used for driver
 *	      debugging.
 *	UInt8 slot:  Which card slot to dump
 */
void VoodooSDHC::dumpRegs(UInt8 slot) {
	IOLog("VoodooSDHCI: Register Dump ******************************************************\n");
	IOLog("VoodooSDHCI: SDMASysAddr:          0x%08X PresentState:         0x%08X\n", 
		this->PCIRegP[slot]->SDMASysAddr, this->PCIRegP[slot]->PresentState);
	IOLog("VoodooSDHCI: BlockSize:                0x%04X BlockCount:               0x%04X\n", 
		this->PCIRegP[slot]->BlockSize, this->PCIRegP[slot]->BlockCount);
	IOLog("VoodooSDHCI: TransferMode:             0x%04X Command:                  0x%04X\n", 
		this->PCIRegP[slot]->TransferMode, this->PCIRegP[slot]->Command);
	IOLog("VoodooSDHCI: HostControl:                0x%02X PowerControl:               0x%02X\n", 
		this->PCIRegP[slot]->HostControl, this->PCIRegP[slot]->PowerControl);
	IOLog("VoodooSDHCI: BlockGapControl:            0x%02X WakeupControl:              0x%02X\n", 
		this->PCIRegP[slot]->BlockGapControl, this->PCIRegP[slot]->WakeupControl);
	IOLog("VoodooSDHCI: ClockControl:             0x%04X TimeoutControl:             0x%02X\n", 
		this->PCIRegP[slot]->ClockControl, this->PCIRegP[slot]->TimeoutControl);
	IOLog("VoodooSDHCI: SoftwareReset:              0x%02X NormalIntStatus:          0x%04X\n", 
		this->PCIRegP[slot]->SoftwareReset, this->PCIRegP[slot]->NormalIntStatus);
	IOLog("VoodooSDHCI: ErrorIntStatus:           0x%04X NormalIntStatusEn:        0x%04X\n", 
		this->PCIRegP[slot]->ErrorIntStatus, this->PCIRegP[slot]->NormalIntStatusEn);
	IOLog("VoodooSDHCI: ErrorIntStatusEn:         0x%04X NormalIntSignalEn:        0x%04X\n", 
		this->PCIRegP[slot]->ErrorIntStatusEn, this->PCIRegP[slot]->NormalIntSignalEn);
	IOLog("VoodooSDHCI: ErrorIntSignalEn:         0x%04X CMD12ErrorStatus:         0x%04X\n", 
		this->PCIRegP[slot]->ErrorIntSignalEn, this->PCIRegP[slot]->CMD12ErrorStatus);
	IOLog("VoodooSDHCI: Capabilities[1]:      0x%08X Capabilities[0]:      0x%08X\n", 
		this->PCIRegP[slot]->Capabilities[1], this->PCIRegP[slot]->Capabilities[0]);
	IOLog("VoodooSDHCI: MaxCurrentCap[1]:     0x%08X MaxCurrentCap[0]:     0x%08X\n", 
		this->PCIRegP[slot]->MaxCurrentCap[1], this->PCIRegP[slot]->MaxCurrentCap[0]);
	IOLog("VoodooSDHCI: ForceEventCMD12ErrStatus: 0x%04X ForceEventErrorIntStatus: 0x%04X\n", 
		this->PCIRegP[slot]->ForceEventCMD12ErrStatus, this->PCIRegP[slot]->ForceEventErrorIntStatus);
	IOLog("VoodooSDHCI: AMDAErrorStatus:            0x%02X Argument              0x%08X\n", 
		this->PCIRegP[slot]->AMDAErrorStatus, PCIRegP[slot]->Argument);
	IOLog("VoodooSDHCI: ADMASystemAddr[1]:    0x%08X ADMASystemAddr[0]:    0x%08lX\n", 
		this->PCIRegP[slot]->ADMASystemAddr[1], this->PCIRegP[slot]->ADMASystemAddr[0]);
	IOLog("VoodooSDHCI: SlotIntStatus:            0x%04X HostControllerVer:        0x%04X\n", 
		this->PCIRegP[slot]->SlotIntStatus, this->PCIRegP[slot]->HostControllerVer);
	IOLog("VoodooSDHCI: Response[1]:          0x%08X Response[0]:          0x%08X\n", 
		this->PCIRegP[slot]->Response[1], this->PCIRegP[slot]->Response[0]);
		IOLog("VoodooSDHCI: Response[3]:          0x%08X Response[2]:          0x%08X\n", 
		this->PCIRegP[slot]->Response[3], this->PCIRegP[slot]->Response[2]);	
	IOLog("VoodooSDHCI: End of Register Dump************************************************\n");
}

/*
 * cardInit:  Initialize a card.  Called upon insertion.  When complete,
 *	      card should be running at full speed and card data
 *	      populated.
 *	UInt8 slot:  Which slot the card is in.
 */
bool VoodooSDHC::cardInit(UInt8 slot)
{
    isHighCapacity = false;
    maxBlock = 0;
    if (!calcClock(slot, 400000) || !powerSD(slot)) return false;
    IOSleep(20);
    if (!SDCommand(slot, SD_GO_IDLE_STATE, SDCR0, 0)) return false;
    bool v2 = SDCommand(slot, SD_SEND_IF_COND, SDCR8, 0x1aa);
    if (!v2) {
        if (!Reset(slot, CMD_RESET | DAT_RESET)) return false;
        PCIRegP[slot]->ErrorIntStatus = 0xffff;
        PCIRegP[slot]->NormalIntStatus = 0xffff;
    } else if ((PCIRegP[slot]->Response[0] & 0xfff) != 0x1aa) {
        return false;
    }
    bool ready = false;
    for (int i = 0; i < 100; ++i) {
        if (!isCardPresent(slot)) return false;
        if (!SDCommand(slot, SD_APP_CMD, SDCR55, 0) ||
            !SDCommand(slot, SD_APP_OP_COND, SDACR41, v2 ? 0x40ff8000 : 0x00ff8000))
            return false;
        if (PCIRegP[slot]->Response[0] & BIT31) { ready = true; break; }
        IOSleep(20);
    }
    if (!ready) return false;
    isHighCapacity = (PCIRegP[slot]->Response[0] & BIT30) != 0;
    if (!SDCommand(slot, SD_ALL_SEND_CID, SDCR2, 0)) return false;
    parseCID(slot);
    if (!SDCommand(slot, SD_SET_RELATIVE_ADDR, SDCR3, 0)) return false;
    RCA = PCIRegP[slot]->Response[0] >> 16;
    if (!RCA || !SDCommand(slot, SD_SEND_CSD, SDCR9, RCA << 16)) return false;
    parseCSD(slot);
    if (!maxBlock || !SDCommand(slot, SD_SELECT_CARD, SDCR7, RCA << 16)) return false;
    IOSleep(10);
    if (!isHighCapacity && !SDCommand(slot, SD_SET_BLOCKLEN, R1, 512)) return false;
    if (!SDCommand(slot, SD_APP_CMD, SDCR55, RCA << 16) ||
        !SDCommand(slot, SD_APP_SET_BUS_WIDTH, SDCR6, 2)) return false;
    if (PCIRegP[slot]->Response[0] & 0x480000) return false;
    PCIRegP[slot]->HostControl = SDHCI_CTRL_4BITBUS;
    if (!calcClock(slot, 25000000)) return false;
    PCIRegP[slot]->BlockSize = 512;
    PCIRegP[slot]->TimeoutControl = 0x0e;
    IOLog("DV5SDHC: card ready HC=%d blocks=%llu\n", isHighCapacity, (UInt64)maxBlock + 1);
    return true;
}

/*
 * isCardPresent:  Return true if card is present, false otherwise
 *	UInt8 slot:  Which slot the card is in
 */
bool VoodooSDHC::isCardPresent(UInt8 slot) {
	return PCIRegP[slot]->PresentState & CardInserted;
}

/*
 * isCardWP:  Return true if card is write protected, false otherwise
 *	UInt8 slot:  Which slot the card is in.
 */
bool VoodooSDHC::isCardWP(UInt8 slot) {
#ifndef READONLY_DRIVER
	return !(this->PCIRegP[slot]->PresentState & WPSwitchLevel);
#else
	return true;
#endif	
}

IOReturn VoodooSDHC::setPowerState ( unsigned long state, IOService * provider )
// Note that it is safe to ignore the whatDevice parameter.
{
	switch (state) {
	case 0: // sleep
#ifdef __DEBUG__
		IOLog("VoodooSDHCI: sleep requested by thread: 0x%08x\n", (int)IOThreadSelf());
#endif //me
		lock.lock();
		break;
	case 1: // wakeup
#ifdef __DEBUG__
		IOLog("VoodooSDHCI: wakeup requested by thread: 0x%08x\n", (int)IOThreadSelf());
#endif //me
		setup(getProvider());
		lock.unlock();
		break;
	} 
	return kIOPMAckImplied;
}

/*
 * LEDControl:  Turns on/off LED on card slot.  Not present on Dell Mini 9.
 *	UInt8 slot:  Which slot the card is in.
 *	bool state:  True for on, false for off
 */
void VoodooSDHC::LEDControl(UInt8 slot, bool state) {
	if (state) {
		this->PCIRegP[slot]->HostControl |= LedControl;
	} else {
		this->PCIRegP[slot]->HostControl &= ~LedControl;
	}
}

/*
 * Reset:  Reset SDHCI host controller.  Reset levels are defined by SDHCI
 *		   standard.
 *	UInt8 slot:  Which host controller to reset
 *	UInt8 type:  Reset type (Command, Data, or Full)
 */
bool VoodooSDHC::Reset(UInt8 slot, UInt8 type)
{
	PCIRegP[slot]->SoftwareReset = type;
	for (int i = 0; i < 1000; ++i) {
		if (!(PCIRegP[slot]->SoftwareReset & type)) return true;
		IODelay(100);
	}
	IOLog("DV5SDHC: reset timeout type=%02x\n", type);
	return false;
}

/*
 * SDCommand:  Send a single command to the SDHCI Host controller.  Return true on
 *			   success, false on failure.  Will spin wait indefinitely if device is
 *			   busy.
 *		UInt8 slot:  Which slot the card to send to is in
 *		UInt8 command:  SDHC command as defined in SDHC Physical Interface
 *		UInt16 response:  Response type to expect for command passed in
 *		UInt32 arg:  Command argument as defined in SDHC Physical Interface
 */
bool VoodooSDHC::SDCommand(UInt8 slot, UInt8 command, UInt16 response,
								UInt32 arg) {
	if (command != 0) {
		int i;
		for (i = 0; i < 1000 && (PCIRegP[slot]->PresentState & ComInhibitCMD); ++i)
			IODelay(100);
		if (i == 1000) return false;
	}

	//if(command 1= COMMANDS?)
	//{
		//Wait for DAT to free up
		//while(this->PCIRegP[slot]->PresentState & ComInhibitDAT);
	//}
	
	switch(response) { //See SD Host Controller Spec Version 2.00 Page 30
		case R0: 
			response = 0;
			break;
		case R1: 
			response = BIT4|BIT3|BIT1;
			break;
		case R1b: 
			response = BIT4|BIT3|BIT1|BIT0;
			break;
		case R2: 
			response = BIT3|BIT0;
			break;
		case R3: 
			response = BIT1;
			break;
		case R4: 
			response = BIT1;
			break;
		case R5: 
			response = BIT4|BIT3|BIT1;
			break;
		case R5b: 
			response = BIT4|BIT3|BIT1|BIT0;
			break;
		case R6: 
			response = BIT4|BIT3|BIT1;
			break;
		case R7: 
			response = BIT4|BIT3|BIT1;
			break;
	}
	PCIRegP[slot]->NormalIntStatus = CmdComplete | ErrorInterrupt;
	PCIRegP[slot]->ErrorIntStatus = 0xffff;
	this->PCIRegP[slot]->Argument = arg;

	if (command == 17 || command == 24)
		response |= BIT5;

	if (command == SD_READ_MULTIPLE_BLOCK) {
		response |= BIT5;
		this->PCIRegP[0]->TransferMode =
			SDHCI_TRNS_READ | SDHCI_TRNS_MULTI |
			SDHCI_TRNS_BLK_CNT_EN | SDHCI_TRNS_ACMD12
#ifdef USE_SDMA
			| SDHCI_TRNS_DMA
#endif
		;
	}

	if (command == SD_WRITE_MULTIPLE_BLOCK) {
		response |= BIT5;
		this->PCIRegP[0]->TransferMode = SDHCI_TRNS_MULTI |
			SDHCI_TRNS_BLK_CNT_EN | SDHCI_TRNS_ACMD12
#ifdef USE_SDMA
			| SDHCI_TRNS_DMA
#endif
		;
	}

	this->PCIRegP[slot]->Command = (command << 8) | response;

	if (command == SD_READ_MULTIPLE_BLOCK || command == SD_WRITE_MULTIPLE_BLOCK ||
		command == SD_READ_SINGLE_BLOCK || command == SD_WRITE_BLOCK)
		return true;
	bool ok = waitIntStatus(CmdComplete);
	if (!ok) IOLog("DV5SDHC: CMD%u failed status=%04x error=%04x\n",
		command, PCIRegP[slot]->NormalIntStatus, PCIRegP[slot]->ErrorIntStatus);
	return ok;
}

/*
 * calcClock:  Calculate card clock rate.  See SDHCI Host Controller spec
 *	       for details on calculation.  Must be called after cardInit.
 *	UInt8 slot:  Host controller/slot number
 *	UInt32 clockspeed:  Maximum desired clock speed
 */
bool VoodooSDHC::calcClock(UInt8 slot, UInt32 clockspeed)
{
    UInt32 base = ((PCIRegP[slot]->Capabilities[0] >> 8) & 0x3f) * 1000000;
    if (!base || !clockspeed) return false;
    UInt32 divider = 1;
    while (divider < 256 && base / divider > clockspeed) divider <<= 1;
    if (base / divider > clockspeed) return false;
    PCIRegP[slot]->ClockControl = 0;
    PCIRegP[slot]->ClockControl = ((divider / 2) << 8) | BIT0;
    for (int i = 0; i < 1000; ++i) {
        if (PCIRegP[slot]->ClockControl & BIT1) {
            PCIRegP[slot]->ClockControl |= BIT2;
            return true;
        }
        IODelay(100);
    }
    IOLog("DV5SDHC: clock timeout\n");
    return false;
}

/*
 * powerSD:  Turn on power to SD Card.  Must pay attention to voltage
 *	     level supported.  This is determined from the Host capability
 *	     register.
 *	UInt8 slot:  Slot the card is in.
 */
bool VoodooSDHC::powerSD(UInt8 slot) {
	this->PCIRegP[slot]->PowerControl = 0;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: in power_sd(slot) function ::  0x%x\n", this->PCIRegP[slot]->Capabilities[0]);
#endif
	if(this->PCIRegP[slot]->Capabilities[0] & CR3v3Support) {
		this->PCIRegP[slot]->PowerControl |= HC3v3;
	} else if(this->PCIRegP[slot]->Capabilities[0] & CR3v0Support) {
		this->PCIRegP[slot]->PowerControl |= HC3v0;
	} else if(this->PCIRegP[slot]->Capabilities[0] & CR1v8Support) {
		this->PCIRegP[slot]->PowerControl |= HC1v8;
	}
	this->PCIRegP[slot]->PowerControl |= SDPower;
		
	return true;
}

/*
 * parseCID:  Parse Card Idenitification information
 *		UInt8 slot:  slot the card is in
 */
void VoodooSDHC::parseCID(UInt8 slot) {
	this->SDCIDReg[slot].MID = (UInt8)(this->PCIRegP[slot]->Response[3] & 0xFF000000) >> 24;
	this->SDCIDReg[slot].OID = (UInt16)(this->PCIRegP[slot]->Response[3] & 0xFFFF00) >> 8;
	this->SDCIDReg[slot].PNM[0] = (UInt8)(this->PCIRegP[slot]->Response[3] & 0xFF);
	this->SDCIDReg[slot].PNM[1] = (UInt8)((this->PCIRegP[slot]->Response[2] & 0xFF000000) >> 24);
	this->SDCIDReg[slot].PNM[2] = (UInt8)((this->PCIRegP[slot]->Response[2] & 0xFF0000) >> 16);
	this->SDCIDReg[slot].PNM[3] = (UInt8)((this->PCIRegP[slot]->Response[2] & 0xFF00) >> 8);
	this->SDCIDReg[slot].PNM[4] = (UInt8)(this->PCIRegP[slot]->Response[2] & 0xFF);
	this->SDCIDReg[slot].PNM[5] = 0;
	this->SDCIDReg[slot].PRV[0] = (UInt8)(this->PCIRegP[slot]->Response[1] & 0xF0000000) >> 28;
	this->SDCIDReg[slot].PRV[1] = (UInt8)(this->PCIRegP[slot]->Response[1] & 0xF000000) >> 24;
	this->SDCIDReg[slot].PSN = (this->PCIRegP[slot]->Response[1] & 0xFFFFFF) << 8;
	this->SDCIDReg[slot].PSN |= (this->PCIRegP[slot]->Response[0] & 0xFF000000) >> 24;
	this->SDCIDReg[slot].MDT[0] = (UInt8)(this->PCIRegP[slot]->Response[0] & 0xFF000) >> 12;
	this->SDCIDReg[slot].MDT[1] = (UInt8)(this->PCIRegP[slot]->Response[1] & 0xF00) >> 8;
}

/*
 * parseCSD:  Parse CSD information
 *		UInt8 slot:  slot the card is in
 */
void VoodooSDHC::parseCSD(UInt8 slot) {
	switch ((UInt8)((this->PCIRegP[slot]->Response[3] & 0xC00000) >> 22)) {
		case 0: // version 1
		{
			UInt8 blLen = (UInt8)((PCIRegP[slot]->Response[2] & 0xF00) >> 8);
			UInt16 cSize = (UInt16)((PCIRegP[slot]->Response[2] & 0x3) << 10);
			cSize |= (UInt16)((PCIRegP[slot]->Response[1] & 0xFFC00000) >> 22);
			UInt8 cSizeMult = (UInt8)((PCIRegP[slot]->Response[1] & 0x000380) >> 7);
			int large_to_small = (1 << (blLen)) / 512;
			maxBlock = (cSize+1) * large_to_small *
			(1 << (cSizeMult+2)) - 1;
		}
			break;
		case 1: // version 2
		{
			int units = (UInt16)(PCIRegP[slot]->Response[1] >> 24);
			units |= (PCIRegP[slot]->Response[1] & 0x00ff0000) >> 8;
			units |= (PCIRegP[slot]->Response[2] & 0x3f) << 16;
			maxBlock = ((UInt32)units + 1) * 1024 - 1;
		}
			break;
		default:
			// donno how to bail out...
			;
	}
}

/*
 * reportRemovability:  Apple API function.  An SD Card is a removeable
 *		        device.  Returns an I/O success.
 *	bool *isRemovable:  Passed back.  Always return true.
 */
IOReturn VoodooSDHC::reportRemovability(bool *isRemovable) {
	*isRemovable = true;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportRemovability\n");
#endif
	return kIOReturnSuccess;
}

/*
 * reportWriteProtection:  Apple API function.  Returns whether the card is
 *		write protected.  Returns an I/O success.
 *	bool *isWriteProtected:  Passed back.  Always return true.
 */
IOReturn VoodooSDHC::reportWriteProtection(bool *isWriteProtected) {
// XXX - how is this supposed to work for multi-slot???
	*isWriteProtected = isCardWP( 0 );
	//*isWriteProtected = true;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportWriteProtection\n");
#endif
	return kIOReturnSuccess;
}

/*
 * setWriteCacheState:  Apple API function.  This driver does not support
 *			write cacheing.	 Returns an I/O success.
 *		bool enabled:  Enable/disable cache
 */
IOReturn VoodooSDHC::setWriteCacheState(bool enabled) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: setWriteCacheState\n");
#endif
	return kIOReturnSuccess;
}

/*
 * reportPollRequirements:  Apple API function.  Report back requirements for
 *                          polling.  This driver must be polled, but the poll
 *			    is cheap.
 *	bool *pollRequired:  This is a return value from this function
 *	bool *pollIsExpensive:  This is a return value from this function
 */
IOReturn VoodooSDHC::reportPollRequirements(bool *pollRequired, bool *pollIsExpensive)
{
	*pollRequired = false;
	*pollIsExpensive = false;
	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::reportMediaState(bool *mediaPresent, bool *changedState)
{
    IOLockLock(mediaStateLock);
    lock.lock();
    bool previous = cardPresence == kCardIsPresent;
    bool present = isCardPresent(0);
    if (!present) cardPresence = kCardNotPresent;
    else if (!previous) {
        if (Reset(0, FULL_RESET)) {
            *(volatile UInt8 *)((char *)PCIRegP[0] + 0xc0) = originalMMC | 1;
            PCIRegP[0]->NormalIntStatusEn = 0xffff;
            PCIRegP[0]->ErrorIntStatusEn = 0xffff;
            cardPresence = cardInit(0) ? kCardIsPresent : kCardNotPresent;
        }
    }
    *mediaPresent = cardPresence == kCardIsPresent;
    *changedState = previous != *mediaPresent;
    lock.unlock();
    IOLockUnlock(mediaStateLock);
    return kIOReturnSuccess;
}

#ifndef __LP64__
IOReturn VoodooSDHC::reportMaxWriteTransfer(UInt64 blockSize,
								UInt64 *max) {
	//Max blocks we can read at once (see Block Count Register)
	*max = 64 * blockSize;

#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportMaxWriteTransfer\n");
#endif /* end DEBUG */

	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::reportMaxReadTransfer (UInt64 blockSize,
											UInt64 *max) {
	//Max blocks we can read at once (see Block Count Register)
	*max = 65536 * blockSize;
	
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportMaxReadTransfer\n");
#endif /* end DEBUG */
	
	return kIOReturnSuccess;
}
#endif /* !__LP64__ */

IOReturn VoodooSDHC::reportMaxValidBlock(UInt64 *maxBlock) {
	*maxBlock = this->maxBlock;

#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportMaxValidBlock\n");
#endif

	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::reportLockability(bool *isLockable) {
	*isLockable = false;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportLockability\n");
#endif
	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::reportEjectability(bool *isEjectable) {
	*isEjectable = false;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportEjectability\n");
#endif
	return kIOReturnSuccess;
}


IOReturn VoodooSDHC::reportBlockSize(UInt64 *blockSize) {
	// Read/write block size is always 512 bytes.  Card's block size
	// is reported but only used in computations of size, not access.
	*blockSize = 512;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: reportBlockSize:  %d\n", *blockSize);
#endif
	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::getWriteCacheState(bool *enabled) {
	*enabled = false;
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: getWriteCacheState\n");
#endif
	return kIOReturnSuccess;
}

char * VoodooSDHC::getVendorString(void) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: getVendorString\n");
#endif
	return("Generic");
}

char * VoodooSDHC::getRevisionString(void) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: getRevisionString\n");
#endif
	return("2");
}

char * VoodooSDHC::getProductString(void) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: getProductString\n");
#endif
	return("SDHCI Controller");
}

char * VoodooSDHC::getAdditionalDeviceInfoString(void) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: getAdditionalDeviceInfoString\n");
#endif
	return("VoodooSDHCI:getAdditionalDeviceInfoString");
}

IOReturn VoodooSDHC::doSynchronizeCache(void) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: doSynchronizeCache\n");
#endif
	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::doLockUnlockMedia(bool doLock) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: doLockUnlockMedia\n");
#endif
	return kIOReturnUnsupported;
}

UInt32 VoodooSDHC::doGetFormatCapacities(UInt64 *capacities, UInt32 capacitiesMaxCount) const {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: doGetFormatCapacities\n");
#endif
	return kIOReturnSuccess;
}

IOReturn VoodooSDHC::doFormatMedia(UInt64 byteCapacity) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: doFormatMedia\n");
#endif
	return kIOReturnUnsupported;
}

IOReturn VoodooSDHC::doEjectMedia(void) {
#ifdef __DEBUG__
	IOLog("VoodooSDHCI: doEjectMedia\n");
#endif
	return kIOReturnUnsupported;
}

bool VoodooSDHC::waitIntStatus(UInt32 maskBits)
{
	for (int cnt = 0; cnt < 10000; ++cnt) {
		UInt16 status = PCIRegP[0]->NormalIntStatus;
		if (status & ErrorInterrupt) return false;
		if ((status & maskBits) == maskBits) {
			PCIRegP[0]->NormalIntStatus = maskBits;
			return true;
		}
		IODelay(100);
	}
	return false;
}

/*
 * readBlockMulti_pio:  Read a set of blocks using multi-block reads and PIO
 *                      not DMA mode.  The host controller must be locked when
 *			this function is called.
 *		IOMemoryDescriptor *buffer:  Buffer operation class.  Defines
 *				read/write, address of operation, etc.
 *		UInt32 block:  Block offset to read/write
 *		UInt32 nblks:  Block count to read/write
 *		UInt32 offset:  Offset from beginning of transfer - where in
 *				final buffer we should begin placing data
 */
IOReturn VoodooSDHC::readBlockMulti_pio(IOMemoryDescriptor *buffer,
					UInt32 block, UInt32 nblks,
					UInt32 offset) {
	UInt8 buff[512];	// Temporary storage for one block
	UInt32 *pBuff;
	IOReturn ret = kIOReturnError;

#ifdef __DEBUG__
	IOLog("VoodooSDHCI: readBlockMulti_pio:  block = %d, nblks = %d\n", block, nblks);
#endif /* __DEBUG__ */

	pBuff = (UInt32*)buff;

#ifndef NO_RESET_WAR	
	// Reset card before every operation.  The Linux driver
	// does this for this host controller. Not sure why.
	Reset(0, CMD_RESET);
	Reset(0, DAT_RESET);
#endif

	/* Enable all interrupts */
	this->PCIRegP[0]->NormalIntStatusEn = -1;
	this->PCIRegP[0]->ErrorIntStatusEn = -1;

	/* Clear pending interrupts */
	this->PCIRegP[0]->NormalIntStatus = 
			(BuffReadReady | XferComplete | CmdComplete);

	/* Set maximum timeout value */
	this->PCIRegP[0]->TimeoutControl = 0xe;

	*(volatile UInt32 *)&(this->PCIRegP[0]->NormalIntStatus) =
		*(volatile UInt32 *)&(this->PCIRegP[0]->NormalIntStatus);

	this->PCIRegP[0]->BlockSize = 512;
	this->PCIRegP[0]->BlockCount = nblks;

	this->PCIRegP[0]->TransferMode = SDHCI_TRNS_READ | SDHCI_TRNS_MULTI |
	  		SDHCI_TRNS_BLK_CNT_EN | SDHCI_TRNS_ACMD12;

	
	// Issue read command to host controller
	SDCommand(0, SD_READ_MULTIPLE_BLOCK, SDCR18, isHighCapacity ? block : block * 512);
	
	// wait for CmdComplete
	if (! waitIntStatus(CmdComplete)) {
		IOLog("VoodooSDHCI: I/O error after command 18: It Status: 0x%x\n", PCIRegP[0]->NormalIntStatus);
		goto out;
	}
	
	for (int i = 0; i < nblks; i++) {
		// wait for BufferReadReady
		if (! waitIntStatus(BuffReadReady)) {
			IOLog("VoodooSDHCI: I/O timeout while waiting for data, Status: 0x%0x\n", PCIRegP[0]->NormalIntStatus);
			goto out;
			
		}
		/* Read block from card */
		read_block_pio(&this->PCIRegP[0]->BufferDataPort, pBuff);

		/* Copy buffer to final location */
		buffer->writeBytes((i + offset) * 512, buff, 1 * 512);
	}
	
	// wait for transfer complete
	if (! waitIntStatus(XferComplete)) {
		IOLog("VoodooSDHCI: I/O timeout during completion... status == 0x%x\n", PCIRegP[0]->NormalIntStatus);
	}
	ret = kIOReturnSuccess;
out:
	return ret;
}

/*
 * sdma_access:  Read / write a set of blocks using multi-block reads in SDMA mode.
 *                       The host controller must be locked when this function is called.
 *		IOMemoryDescriptor *buffer:  Buffer operation class.  Defines
 *				read/write, address of operation, etc.
 *		UInt32 block:  Block offset to read/write
 *		UInt32 nblks:  Block count to read/write
 *      bool   read: true if read, false if write
 */
IOReturn VoodooSDHC::sdma_access(IOMemoryDescriptor *buffer,
                    UInt32 block, UInt32 nblks, bool read) {
    if (!nblks || nblks > SDMA_BUFFER_SIZE / 512) return kIOReturnBadArgument;
    if (!read && isCardWP(0)) return kIOReturnNotWritable;
#ifdef READONLY_DRIVER
    if (!read) return kIOReturnNotWritable;
#endif
    UInt32 length = nblks * 512;
    if (!read && buffer->readBytes(0, virtSdmaBuff, length) != length)
        return kIOReturnUnderrun;
    PCIRegP[0]->NormalIntSignalEn = 0;
    PCIRegP[0]->ErrorIntSignalEn = 0;
    PCIRegP[0]->NormalIntStatusEn = 0xffff;
    PCIRegP[0]->ErrorIntStatusEn = 0xffff;
    PCIRegP[0]->NormalIntStatus = 0xffff;
    PCIRegP[0]->ErrorIntStatus = 0xffff;
    PCIRegP[0]->TimeoutControl = 0x0e;
    PCIRegP[0]->SDMASysAddr = physSdmaBuff;
    PCIRegP[0]->BlockSize = 512 | SDMA_BUFFER_SIZE_IN_REG;
    PCIRegP[0]->BlockCount = nblks;
    LEDControl(0, true);
    OSSynchronizeIO();
    bool command = SDCommand(0, read ? SD_READ_MULTIPLE_BLOCK : SD_WRITE_MULTIPLE_BLOCK,
                             SDCR18, isHighCapacity ? block : block * 512);
    bool ok = command && waitIntStatus(CmdComplete);
    if (ok && (PCIRegP[0]->Response[0] & (read ? 0xcff80000 : 0xeff80000))) ok = false;
    if (ok) ok = waitIntStatus(XferComplete);
    OSSynchronizeIO();
    if (!ok) IOLog("DV5SDHC: transfer failed block=%u count=%u status=%04x error=%04x\n",
        block, nblks, PCIRegP[0]->NormalIntStatus, PCIRegP[0]->ErrorIntStatus);
    // Revision 0 requires resetting command/data circuits after each request.
    bool reset = Reset(0, CMD_RESET | DAT_RESET);
    LEDControl(0, false);
    PCIRegP[0]->NormalIntStatus = 0xffff;
    PCIRegP[0]->ErrorIntStatus = 0xffff;
    if (!ok || !reset) return kIOReturnIOError;
    if (read && buffer->writeBytes(0, virtSdmaBuff, length) != length)
        return kIOReturnUnderrun;
    return kIOReturnSuccess;
}

/*
 * readBlockSingle_pio:  Read a single block from the card using PIO not DMA
 *			 mode.  The host controller must be locked when this
 *			 function is called.
 *		UInt8 *buff:  Temporary buffer for data
 *		UInt32 block:  Block offset to read/write
 */
IOReturn VoodooSDHC::readBlockSingle_pio(UInt8 *buff, UInt32 block) {
	UInt32 *pBuff;
	int cnt, pass;
	IOReturn ret;

#ifndef NO_RESET_WAR	
	// Reset card before every operation.  The Linux driver does this for
	// this host controller. Not sure why
	Reset(0, CMD_RESET);
	Reset(0, DAT_RESET);
#endif /* NO_RESET_WAR */

	pBuff = (UInt32*)buff;

	/* Set transfer mode to single block */
	this->PCIRegP[0]->TransferMode = BIT4;

	/* Enable interrupt flags */
	this->PCIRegP[0]->NormalIntStatusEn = -1;
	this->PCIRegP[0]->ErrorIntStatusEn = -1;

	/* Clear pending interrupts */
	this->PCIRegP[0]->NormalIntStatus = 
			(BuffReadReady | XferComplete | CmdComplete);

	/* Set maximum timeout value */
	this->PCIRegP[0]->TimeoutControl = 0xe;

#ifdef __DEBUG__
	IOLog("VoodooSDHCI Int Status 0x%x Timeout = 0x%x\n",
		*(volatile UInt32 *)&(this->PCIRegP[0]->NormalIntStatus), 
		this->PCIRegP[0]->TimeoutControl);

	//IOLog("VoodooSDHCI:  state1 = 0x%x response = 0x%x\n",
	//	this->PCIRegP[0]->PresentState, this->PCIRegP[0]->Response[0]);
#endif /* __DEBUG__ */

	*(volatile UInt32 *)&(this->PCIRegP[0]->NormalIntStatus) =
		*(volatile UInt32 *)&(this->PCIRegP[0]->NormalIntStatus);

	SDCommand(0, SD_READ_SINGLE_BLOCK, SDCR17, isHighCapacity ? block : block * 512);

	cnt = pass = 0;

	//IOLog("VoodooSDHCI:  state2 = 0x%x response = 0x%x\n",
	//	this->PCIRegP[0]->PresentState, this->PCIRegP[0]->Response[0]);

	while((this->PCIRegP[0]->NormalIntStatus & BuffReadReady) !=
							BuffReadReady) {
		if (this->PCIRegP[0]->NormalIntStatus & 0x8000) {
			IOLog("VoodooSDHCI: S Returning error:  0x%x\n", *(volatile UInt32 *) & (this->PCIRegP[0]->NormalIntStatus));
			ret = kIOReturnError;
			goto out;
		}
		cnt++;
		if (cnt > 100000) {
			cnt = 0;
			pass++;
			IOLog("VoodooSDHCI:  Stuck in while loop 1: pass = %d"
				" status = 0x%x state = 0x%x\n", pass, 
				*(volatile UInt32 *)&(this->PCIRegP[0]->
					NormalIntStatus),
				this->PCIRegP[0]->PresentState);
			if (pass > 10) {
				ret = kIOReturnError;
				goto out;
			}
		}
			::IODelay(10);
	}

	/* Read block from card */
	read_block_pio(&this->PCIRegP[0]->BufferDataPort, pBuff);

	ret = kIOReturnSuccess;

out:
	this->PCIRegP[0]->NormalIntStatus =
				(BuffReadReady|XferComplete|CmdComplete);
	return ret;
}

/*
 * writeBlockMulti_pio:  Write multiple blocks to the card using PIO not DMA
 *			 mode.  The host controller must be locked when this
 *			 function is called.
 *		IOMemoryDescriptor *buffer:  Buffer operation class.  Defines
 *				read/write, address of operation, etc.
 *		UInt32 block:  Block offset to read/write
 *		UInt32 nblks:  Number of blocks to read/write
 *		UInt32 offset:  Offset from beginning of transfer - where in
 *				final buffer we should begin placing data
 */
IOReturn VoodooSDHC::writeBlockMulti_pio(IOMemoryDescriptor *buffer,
				UInt32 block, UInt32 nblks, UInt32 offset) {
	UInt8 buff[512];	// Temporary storage for data block
	int cnt, pass;
	UInt32 *pBuff;
	IOReturn ret;

#ifndef NO_RESET_WAR
	// Reset card before every operation.  The Linux driver does this
	// for this host controller.  Not sure why.
	Reset(0, CMD_RESET);
	Reset(0, DAT_RESET);
#endif
	
	this->PCIRegP[0]->NormalIntStatusEn = -1;
	this->PCIRegP[0]->ErrorIntStatusEn = -1;
	this->PCIRegP[0]->NormalIntStatus = 
			BuffWriteReady | XferComplete | CmdComplete;
	this->PCIRegP[0]->TimeoutControl = 0xe;

	this->PCIRegP[0]->BlockSize = 512;
	this->PCIRegP[0]->BlockCount = nblks;

	SDCommand(0, SD_APP_CMD, SDCR55, this->RCA << 16);
	SDCommand(0, SD_APP_SET_WR_BLK_ERASE_COUNT, SDCR23, nblks);
	SDCommand(0, SD_WRITE_MULTIPLE_BLOCK, SDCR24, isHighCapacity ? block : block * 512);

	for (int i = 0; i < nblks; i++) {
		buffer->readBytes((offset + i) * 512, buff, 1 * 512);

		pBuff = (UInt32*)buff;

		cnt = pass = 0;
                while(!(this->PCIRegP[0]->PresentState &
                                                      SDHCI_SPACE_AVAILABLE)) {
			cnt++;

			if (this->PCIRegP[0]->NormalIntStatus & 0x8000) {
				IOLog("VoodooSDHCI 2 Returning error:  0x%x\n",
			      		*(volatile UInt32 *)
			      		&(this->PCIRegP[0]->NormalIntStatus));
				ret = kIOReturnError;
				goto out;
			}
			if (cnt > 100000) {
				cnt = 0;
				pass++;
				IOLog("VoodooSDHCI:  Stuck in while loop 2: pass = %d"
			      		" status = 0x%x\n", pass,
			      		this->PCIRegP[0]->NormalIntStatus);
				if (pass > 10) {
					ret = kIOReturnError;
					goto out;
				}
			}	
			::IODelay(10);
		}

                this->PCIRegP[0]->NormalIntStatus =
                                this->PCIRegP[0]->NormalIntStatus;

		for (int j = 0; j < 128; j++) {
			this->PCIRegP[0]->BufferDataPort = *pBuff;
			pBuff++;			
		}

	}

	cnt = pass = 0;
	while ((this->PCIRegP[0]->NormalIntStatus & XferComplete) !=
	       					XferComplete) {
		cnt++;
		if (this->PCIRegP[0]->NormalIntStatus & 0x8000) {
			IOLog("VoodooSDHCI 3 Returning error:  0x%x\n",
		      		*(volatile UInt32 *)
		      		&(this->PCIRegP[0]->NormalIntStatus));
			ret = kIOReturnError;
			goto out;
		}

		if (cnt > 100000) {
			cnt = 0;
			pass++;
			IOLog("VoodooSDHCI:  Stuck in while loop 3: pass = %d"
		      		" status = 0x%x\n", pass,
		      		this->PCIRegP[0]->NormalIntStatus);
			if (pass > 10) {
				ret = kIOReturnError;
				goto out;
			}
		}
	}
	this->PCIRegP[0]->NormalIntStatus =
				BuffWriteReady | XferComplete | CmdComplete;	
	ret = kIOReturnSuccess;

out:
	return ret;
}

/*
 * writeBlockSingle_pio:  Read a single block from the card using PIO not DMA
 *			  mode.  The host controller must be locked when this
 *			  function is called.
 *		IOMemoryDescriptor *buffer:  Buffer operation class.  Defines
 *				read/write, address of operation, etc.
 *		UInt32 block:  Block offset to read/write
 *		UInt32 offset:  Offset from beginning of transfer - where in
 *				final buffer we should begin placing data
 */
IOReturn VoodooSDHC::writeBlockSingle_pio(IOMemoryDescriptor *buffer,
			UInt32 block, UInt32 offset) {
	UInt8 buff[512];	// Temporary storage for data block
	int cnt, pass;
	UInt32 *pBuff;
	IOReturn ret;

	pBuff = (UInt32*)buff;

	buffer->readBytes(offset * 512, buff, 1 * 512);

#ifndef NO_RESET_WAR
	// Reset card before every operation.  The Linux driver does this
	// for this host controller.  Not sure why.
	Reset(0, CMD_RESET);
	Reset(0, DAT_RESET);
#endif

	this->PCIRegP[0]->TransferMode = 0;
	this->PCIRegP[0]->NormalIntStatusEn = -1;
	this->PCIRegP[0]->ErrorIntStatusEn = -1;
	this->PCIRegP[0]->NormalIntStatus = 
				BuffWriteReady | XferComplete | CmdComplete;
	this->PCIRegP[0]->TimeoutControl = 0xe;

	SDCommand(0, SD_WRITE_BLOCK, SDCR24, isHighCapacity ? block : block * 512);

	cnt = pass = 0;
	while ((this->PCIRegP[0]->NormalIntStatus & BuffWriteReady) !=
							BuffWriteReady) {
		cnt++;

		if (this->PCIRegP[0]->NormalIntStatus & 0x8000) {
			IOLog("VoodooSDHCI: 2 Returning error:  0x%x\n",
				*(volatile UInt32 *)
					&(this->PCIRegP[0]->NormalIntStatus));
			ret = kIOReturnError;
			goto out;
		}

		if (cnt > 100000) {
			cnt = 0;
			pass++;
			IOLog("VoodooSDHCI:  Stuck in while loop 2: pass = %d"
				" status = 0x%x\n", pass,
				this->PCIRegP[0]->NormalIntStatus);
			if (pass > 10) {
				ret = kIOReturnError;
				goto out;
			}
		}				
	}

	for (int j = 0; j < 128; j++) {
		this->PCIRegP[0]->BufferDataPort = *pBuff;
		pBuff++;			
	}

	cnt = pass = 0;
	while ((this->PCIRegP[0]->NormalIntStatus & XferComplete) !=
							XferComplete) {
		cnt++;

		if (this->PCIRegP[0]->NormalIntStatus & 0x8000) {
			IOLog("VoodooSDHCI 3 Returning error:  0x%x\n",
				*(volatile UInt32 *)
					&(this->PCIRegP[0]->NormalIntStatus));
			ret = kIOReturnError;
			goto out;
		}

		if (cnt > 100000) {
			cnt = 0;
			pass++;
			IOLog("VoodooSDHCI:  stuck in while loop #3: pass = %d"
				" status = 0x%x\n", pass,
				this->PCIRegP[0]->NormalIntStatus);
			if (pass > 10) {
				ret = kIOReturnError;
				goto out;
			}
		}
	}
	this->PCIRegP[0]->NormalIntStatus =
			BuffWriteReady | XferComplete | CmdComplete;	
	ret = kIOReturnSuccess;

out:
	return ret;
}

/*
 * doAsyncReadWrite:  Guts of the driver.  Perform reads and writes.  This
 *		      function must be reentrant.  Further, the completion
 *		      action may result in another call to this function.
 *		      This function may block.
 *		      Returns success or failure.
 *		IOMemoryDescriptor *buffer:  Buffer operation class.  Defines
 *				read/write, address of operation, etc.
 *		UInt32 block:  Block offset to read/write
 *
 *		IOStorageCompletion completion:  Action to perform upon
 *				completion of operation
 */
#ifdef __LP64__
IOReturn VoodooSDHC::doAsyncReadWrite(IOMemoryDescriptor *buffer,
    UInt64 block, UInt64 nblks, IOStorageAttributes *attributes, IOStorageCompletion *completion)
{
    if (!buffer || !completion || !completion->action || !nblks ||
        block > maxBlock || nblks > (UInt64)maxBlock + 1 - block ||
        nblks > buffer->getLength() / 512) return kIOReturnBadArgument;
#ifdef READONLY_DRIVER
    if (buffer->getDirection() != kIODirectionIn) return kIOReturnNotWritable;
#endif
    if (buffer->getDirection() != kIODirectionIn && buffer->getDirection() != kIODirectionOut)
        return kIOReturnBadArgument;
    lock.lock();
    IOReturn result = kIOReturnSuccess;
    UInt64 offset = 0;
    while (offset < nblks) {
        if (cardPresence != kCardIsPresent || !isCardPresent(0)) {
            result = kIOReturnNoMedia;
            break;
        }
        UInt32 count = MIN(nblks - offset, SDMA_BUFFER_SIZE / 512);
        IOMemoryDescriptor *slice = IOSubMemoryDescriptor::withSubRange(
            buffer, offset * 512, count * 512, buffer->getDirection());
        if (!slice) { result = kIOReturnNoMemory; break; }
        result = sdma_access(slice, block + offset, count,
                            buffer->getDirection() == kIODirectionIn);
        slice->release();
        if (result != kIOReturnSuccess) break;
        offset += count;
    }
    lock.unlock();
    // Synchronous failures are returned to the caller; only accepted I/O is completed.
    if (result != kIOReturnSuccess) return result;
    completion->action(completion->target, completion->parameter, result, nblks * 512);
    return kIOReturnSuccess;
}
#endif

void VoodooSDHC::handleInterrupt()
{
	IOLockLock(sdmaCond);
	IOLockWakeup(sdmaCond, sdmaCond, true);
	IOLockUnlock(sdmaCond);
}

void VoodooSDHC::handleTimer()
{
	bool mediaPresent, changedState;
	reportMediaState(&mediaPresent, &changedState);
	if (changedState)
		messageClients(
			kIOMessageMediaStateHasChanged,
			(void*)(mediaPresent ? kIOMediaStateOnline: kIOMediaStateOffline),
			0);
	timerSrc->setTimeoutMS(1000);
}

void VoodooSDHC::interruptHandler(OSObject *owner, IOInterruptEventSource *, int)
{
	VoodooSDHC *self = static_cast<VoodooSDHC*>(owner);
	self->handleInterrupt();
}

bool VoodooSDHC::interruptFilter(OSObject *owner, IOFilterInterruptEventSource *)
{
	if (OSDynamicCast(VoodooSDHC, owner)) {
		return true;
	}
	return false;
}

void VoodooSDHC::timerHandler(OSObject *owner, IOTimerEventSource *)
{
	VoodooSDHC *self = static_cast<VoodooSDHC*>(owner);
	self->handleTimer();
}
