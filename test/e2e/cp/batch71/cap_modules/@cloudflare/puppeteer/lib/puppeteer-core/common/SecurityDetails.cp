// Migrated from TypeScript (lib/puppeteer-core/common/SecurityDetails.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The SecurityDetails class represents the security details of a
 * response that was received over a secure connection.
 *
 * @public
 */
class SecurityDetails {
    _priv_subjectName: string = "";
    _priv_issuer: string = "";
    _priv_validFrom: string = "";
    _priv_validTo: string = "";
    _priv_protocol: string = "";
    _priv_sanList: string = "";
    /**
     * @internal
     */
    pub static fn init(securityPayload: JsVal): SecurityDetails {
        let self_val: SecurityDetails = SecurityDetails{};
        self_val._priv_subjectName = securityPayload.subjectName;
        self_val._priv_issuer = securityPayload.issuer;
        self_val._priv_validFrom = securityPayload.validFrom;
        self_val._priv_validTo = securityPayload.validTo;
        self_val._priv_protocol = securityPayload.protocol;
        self_val._priv_sanList = securityPayload.sanList;
        return self_val;
    }
    /**
     * The name of the issuer of the certificate.
     */
    pub fn issuer(): JsVal {
        return _._priv_issuer;
    }
    /**
     * {@link https://en.wikipedia.org/wiki/Unix_time | Unix timestamp}
     * marking the start of the certificate's validity.
     */
    pub fn validFrom(): JsVal {
        return _._priv_validFrom;
    }
    /**
     * {@link https://en.wikipedia.org/wiki/Unix_time | Unix timestamp}
     * marking the end of the certificate's validity.
     */
    pub fn validTo(): JsVal {
        return _._priv_validTo;
    }
    /**
     * The security protocol being used, e.g. "TLS 1.2".
     */
    pub fn protocol(): JsVal {
        return _._priv_protocol;
    }
    /**
     * The name of the subject to which the certificate was issued.
     */
    pub fn subjectName(): JsVal {
        return _._priv_subjectName;
    }
    /**
     * The list of {@link https://en.wikipedia.org/wiki/Subject_Alternative_Name | subject alternative names (SANs)} of the certificate.
     */
    pub fn subjectAlternativeNames(): JsVal {
        return _._priv_sanList;
    }
}

export { SecurityDetails };
