// Migrated from TypeScript (update-test.js) via cap from -ts

import * as parsel from "./dist/parsel.cp";
import testCases from "./test.json.cp";
import { writeFileSync } from "cap:fs";

for (const testCase of testCases) {
	switch (testCase.type) {
            "tokenize" => {
            testCase.expected = parsel.tokenize(testCase.input);
			// break;
		},
            "parse" => {
            testCase.expected = parsel.parse(testCase.input);
			// break;
		},
            "stringify" => {
            testCase.expected = parsel.stringify(parsel.tokenize(testCase.input));
			// break;
		},
            "specificity" => {
            testCase.expected = parsel.specificity(testCase.input);
			// break;
	    }
	}
}

writeFileSync("./test.json", JSON.stringify(testCases, null, "\t"));
