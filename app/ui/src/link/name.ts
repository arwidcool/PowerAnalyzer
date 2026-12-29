/** The unit's address on the USB cable (firmware NetCfg.h, NET_USB_IP). Every other address is the Ethernet cable. */
const USB_IP = '10.77.0.1';

/** Name of the link to a unit at `host`, an address with or without a port. */
export const linkName = (host: string): 'USB' | 'Ethernet' => (host.replace(/:\d+$/, '') === USB_IP ? 'USB' : 'Ethernet');
