// Build-time aliases for private, whole class tokens. Never alias persisted
// keys, runtime values, form fields or names used by inline action handlers.
// Only add tokens that name CSS classes exclusively. The same pass runs on
// the optional test selectors. No lookup map is shipped to the router UI.
const names = `
allRecorded avatar bandCaption batchActions billActions billSample billStats billTabs
browseFile changeLog cleanGrid clientActions clientGrid clientHead clientName clientSection
clientTools customerPlot dangerZone demoLabel desktop deviceSplit deviceTabs dueBill
endLabel entryActions expText eyeBtn eyebrow fileSlot findClient firstForm fwHero fwSamples
glass graceText hardwareArt helpPhone heroActions heroInfo heroTags labIntro labLayout
launch launchTop legend linkStamp listSummary liveLink macShortcut meter metric mobile
modelLine moreCards openUsage owHeader owHome owMain passWrap pathMap planLine planOptions
portalLayout probeRows pwHint quickRanges rangeTitle readout receiptActions reviewName
speedPair startView studio summaryDot swapArrow swapCompare swapDivider swapUser
switchLink tagJump themePicker themeSetting usageLink usageOpen usagePerson viaLine
wanText welcomeInfo wifiChoice wifiHint wifiIntro wifiOff wifiProfiles wifiReview
`.trim().split(/\s+/);
const alphabet='abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ';
const codes = new Map(names.map((name,i)=>[name, String.fromCharCode(65+Math.floor(i/alphabet.length))+alphabet[i%alphabet.length]]));
const terms=new RegExp('\\b('+names.join('|')+')\\b','g');
module.exports = source => source.replace(terms,word=>codes.get(word));
